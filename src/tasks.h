#ifndef TASKS_H_
#define TASKS_H_

#if defined(TASKS_IMPLEMENTATION) && !defined(BOOKSTORE_IMPLEMENTATION)
#define BOOKSTORE_IMPLEMENTATION
#endif // defined(TASKS_IMPLEMENTATION) && !defined(BOOKSTORE_IMPLEMENTATION)

#include "../bookstore/aatree.h"
#include "../bookstore/arena.h"
#include "../bookstore/string.h"

typedef struct {
    i32 year, month, day;
    i32 hour, minute, second;
} HUID;

#define HUID_LENGTH 15
#define HUID_FMT    "%04d%02d%02d-%02d%02d%02d"
#define HUID_ARG(huid)                                                         \
    (huid).year, (huid).month, (huid).day, (huid).hour, (huid).minute,         \
        (huid).second

bool tasks_parse_huid(StringView sv, HUID *out);

typedef struct {
    StringView title;
    i32 priority;
} TaskNew;

typedef enum {
    TASK_UPDATE_NONE = 0,
    TASK_UPDATE_TITLE = BITSET_SET(0, 1),
    TASK_UPDATE_PRIORITY = BITSET_SET(0, 2),
    TASK_UPDATE_IS_OPEN = BITSET_SET(0, 3),
} TaskUpdateMask;

typedef struct {
    StringView title;
    i32 priority;
    bool is_open;
} TaskUpdate;

typedef struct {
    HUID huid;
    StringView title;
    i32 priority;
} TaskOpen;

AANODE_TYPEDEF(TaskOpen, TaskOpenNode);
AATREE_TYPEDEF(TaskOpenNode, TaskOpenTree);
AATREE_DECLARE(TaskOpen, TaskOpenNode, TaskOpenTree);

typedef struct {
    HUID huid;
    StringView title;
    i32 priority;
    bool is_open;
} Task;

AANODE_TYPEDEF(Task, TaskNode);
AATREE_TYPEDEF(TaskNode, TaskTree);
AATREE_DECLARE(Task, TaskNode, TaskTree);

char *tasks_find_database(Arena *arena, char *current_dir);
bool tasks_new(Arena *arena, const char *database, TaskNew task, HUID *out);
bool tasks_update(Arena *arena, const char *database, HUID huid,
                  TaskUpdate task, u8 update_mask);
bool tasks_list(Arena *arena, const char *database, TaskTree *out);
bool tasks_list_open(Arena *arena, const char *database, TaskOpenTree *out);

#ifdef TASKS_IMPLEMENTATION
#include "../bookstore/system.h"
#include <errno.h>
#include <stdio.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define sleep(n) Sleep((n) * 1000)
#endif

internal HUID tasks__create_huid(void) {
    time_t now = time(NULL);
    struct tm *parts = gmtime(&now);
    HUID huid = {.year = parts->tm_year + 1900,
                 .month = parts->tm_mon,
                 .day = parts->tm_mday,
                 .hour = parts->tm_hour,
                 .minute = parts->tm_min,
                 .second = parts->tm_sec};
    return huid;
}

bool tasks_parse_huid(StringView sv, HUID *out) {
#define PARSE_N(sv, n, out)                                                    \
    do {                                                                       \
        StringView n_sv = sv_strip_start(sv, n);                               \
        if (n_sv.count < n) return false;                                      \
        out = sv_parse_i32(&n_sv, 10);                                         \
        if (n_sv.count) return false;                                          \
    } while (0)

    PARSE_N(&sv, 4, out->year);
    PARSE_N(&sv, 2, out->month);
    PARSE_N(&sv, 2, out->day);
    if (!sv.count || sv_shift(&sv) != '-') return false;
    PARSE_N(&sv, 2, out->hour);
    PARSE_N(&sv, 2, out->minute);
    PARSE_N(&sv, 2, out->second);
    return true;

#undef PARSE_N
}

internal bool tasks__parse_task(StringView *sv, const char *path, Task *out) {
    i32 line = 1;

#define TRIM_WITH_NEWLINE(sv)                                                  \
    while ((sv)->count) {                                                      \
        char c = sv_get(*(sv), 0);                                             \
        if (!isspace(c)) break;                                                \
        line += c == '\n';                                                     \
        sv_shift((sv));                                                        \
    }
#define TRIM_WITHOUT_NEWLINE(sv)                                               \
    while ((sv)->count) {                                                      \
        char c = sv_get(*(sv), 0);                                             \
        if (c == '\n' || !isspace(c)) break;                                   \
        sv_shift(sv);                                                          \
    }

    TRIM_WITH_NEWLINE(sv);
    if (!sv_shift_expect(sv, '#')) {
        log_error("%s:%d: Missing # at start of file", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    out->title = sv_cut_delimiter(sv, '\n');
    if (!out->title.count) {
        log_error("%s:%d: Missing title", path, line);
        return false;
    }
    line++;

    TRIM_WITH_NEWLINE(sv);
    if (!sv_shift_expect(sv, '-')) {
        log_error("%s:%d: Missing - after title", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    if (!sv_strip_prefix(sv, SV_FROM_LITERAL("PRIORITY"))) {
        log_error("%s:%d: Missing PRIORITY specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    if (!sv_shift_expect(sv, ':')) {
        log_error("%s:%d: Missing : after PRIORITY specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    // Bypass `sv_parse_i32` trimming
    if (sv->count && sv_get(*sv, 0) == '\n') {
        log_error("%s:%d: Missing PRIORITY integer", path, line);
        return false;
    }
    i32 start = sv->count;
    out->priority = sv_parse_i32(sv, 10);
    if (sv->count == start) {
        log_error("%s:%d: Invalid PRIORITY integer", path, line);
        return false;
    }
    if (!sv_shift_expect(sv, '\n')) {
        log_info("priority = %d", out->priority);
        log_error("%s:%d: Missing newline after PRIORITY specifier", path,
                  line);
        return false;
    }
    line++;

    TRIM_WITH_NEWLINE(sv);
    if (!sv_shift_expect(sv, '-')) {
        log_error("%s:%d: Missing - after PRIORITY specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    if (!sv_strip_prefix(sv, SV_FROM_LITERAL("STATUS"))) {
        log_error("%s:%d: Missing STATUS specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    if (!sv_shift_expect(sv, ':')) {
        log_error("%s:%d: Missing : after STATUS specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    if (sv_strip_prefix(sv, SV_FROM_LITERAL("CLOSED"))) {
        out->is_open = false;
    } else if (sv_strip_prefix(sv, SV_FROM_LITERAL("OPEN"))) {
        out->is_open = true;
    } else {
        log_error("%s:%d: Invalid STATUS specifier", path, line);
        return false;
    }
    if (sv->count && !isspace(sv_get(*sv, 0))) {
        log_error("%s:%d: Invalid STATUS specifier", path, line);
        return false;
    }
    TRIM_WITHOUT_NEWLINE(sv);
    sv_shift_expect(sv, '\n');

    return true;

#undef TRIM_WITH_NEWLINE
#undef TRIM_WITHOUT_NEWLINE
}

internal Order tasks__compare_huid(HUID a, HUID b) {
    Order ord;
    ord = COMPARE_BASIC(a.year, b.year);
    if (ord != ORDER_EQ) return ord;
    ord = COMPARE_BASIC(a.month, b.month);
    if (ord != ORDER_EQ) return ord;
    ord = COMPARE_BASIC(a.day, b.day);
    if (ord != ORDER_EQ) return ord;
    ord = COMPARE_BASIC(a.hour, b.hour);
    if (ord != ORDER_EQ) return ord;
    ord = COMPARE_BASIC(a.minute, b.minute);
    if (ord != ORDER_EQ) return ord;
    return COMPARE_BASIC(a.second, b.second);
}

#define COMPARE_TASKS(a, b)                                                    \
    (a).priority<(b).priority ? ORDER_GT : (a).priority>(b).priority ?         \
        ORDER_LT :                                                             \
        tasks__compare_huid((a).huid, (b).huid)
#define COMPARE_TASKS_DESC(a, b) flip_order(COMPARE_TASKS(a, b))

AATREE_HELPERS(TaskOpenNode, TaskOpenTree);
AATREE_DEFINE_COMPLEX(TaskOpen, TaskOpenNode, COMPARE_TASKS, TaskOpenTree);
AATREE_DEFINE_COMPLEX_PREFIX(TaskOpen, TaskOpenNode, COMPARE_TASKS_DESC,
                             TaskOpenTree, OpenTaskTree_desc);

AATREE_HELPERS(TaskNode, TaskTree);
AATREE_DEFINE_COMPLEX(Task, TaskNode, COMPARE_TASKS, TaskTree);
AATREE_DEFINE_COMPLEX_PREFIX(Task, TaskNode, COMPARE_TASKS_DESC, TaskTree,
                             TaskTree_desc);

#undef COMPARE_TASKS
#undef COMPARE_TASKS_DESC

char *tasks_find_database(Arena *arena, char *current_dir) {
    StringView dir_sv = sv_from_cstr(current_dir);
#ifdef _WIN32
    TODO("determine recursion finished on windows");
    if (false) {
#else
    if (sv_eq(dir_sv, SV_FROM_LITERAL(SYSTEM_PATH_DELIMITER_STRING))) {
#endif // _WIN32
        log_error("Could not find tasks database");
        return NULL;
    }

    Lifetime lt = lifetime_begin(arena);
    // TODO: do this by shallow walking directory entries (introduce that API to
    // bookstore)
    FilePaths paths = file_paths_new(lt.arena, 64);
    if (!list_directory(arena, current_dir, &paths)) return NULL;
    ARRAY_FOREACH(paths, i, FilePath path, {
        StringView path_sv = sv_from_cstr(path);
        path_sv = get_basename(path_sv);
        if (sv_eq(path_sv, SV_FROM_LITERAL("tasks"))) {
            return arena_sprintf(arena,
                                 "%s" SYSTEM_PATH_DELIMITER_STRING SV_FMT,
                                 current_dir, SV_ARG(path_sv));
        }
    });
    lifetime_end(lt);

    StringView dirname = get_dirname(dir_sv);
    char *end = (char *)&dirname.data[dirname.count];
    *end = '\0';

    return tasks_find_database(arena, current_dir);
}

const StringView TASK_FILENAME = SV_FROM_LITERAL("TASK.md");

bool tasks_new(Arena *arena, const char *database, TaskNew task, HUID *out) {
    DEFER_SETUP(bool, true);

    Lifetime lt = lifetime_begin(arena);

    HUID huid = tasks__create_huid();

    StringBuilder path = sb_new(lt.arena,
                                strlen(database) + 1 + HUID_LENGTH + 1 +
                                    TASK_FILENAME.count + 1);
    sb_appendf(&path, "%s/" HUID_FMT, database, HUID_ARG(huid));
    sb_push_null(&path);

    if (!make_directory(path.items, true)) {
        if (errno == EEXIST) {
            sleep(1);
            DEFER_RETURN(tasks_new(arena, database, task, out));
        }
        DEFER_RETURN(false);
    }

    if (out) *out = huid;

    sb_pop(&path);
    sb_push(&path, SYSTEM_PATH_DELIMITER);
    sb_append_sv(&path, TASK_FILENAME);
    sb_push_null(&path);

    StringView contents =
        sv_printf(lt.arena, "# " SV_FMT "\n\n- PRIORITY: %d\n- STATUS: OPEN\n",
                  SV_ARG(task.title), task.priority);
    if (!write_file(path.items, contents)) DEFER_RETURN(false);

    DEFER_LABEL({ lifetime_end(lt); })
}

bool tasks_update(Arena *arena, const char *database, HUID huid,
                  TaskUpdate task, u8 update_mask) {
    DEFER_SETUP(bool, true);

    Lifetime lt = lifetime_begin(arena);
    StringBuilder path = sb_new(lt.arena,
                                strlen(database) + 1 + HUID_LENGTH + 1 +
                                    TASK_FILENAME.count + 1);
    sb_appendf(&path, "%s/" HUID_FMT "/" SV_FMT, database, HUID_ARG(huid),
               SV_ARG(TASK_FILENAME));
    sb_push_null(&path);

    StringView contents = read_entire_file(lt.arena, path.items);
    if (contents.count < 0) return false;

    Task existing = {0};
    if (!tasks__parse_task(&contents, path.items, &existing)) return false;
    if (update_mask & TASK_UPDATE_TITLE) existing.title = task.title;
    if (update_mask & TASK_UPDATE_PRIORITY) existing.priority = task.priority;
    if (update_mask & TASK_UPDATE_IS_OPEN) existing.is_open = task.is_open;

    StringView result = sv_printf(
        lt.arena, "# " SV_FMT "\n\n- PRIORITY: %d\n- STATUS: %s\n" SV_FMT,
        SV_ARG(existing.title), existing.priority,
        existing.is_open ? "OPEN" : "CLOSED", SV_ARG(contents));
    if (!write_file(path.items, result)) DEFER_RETURN(false);

    DEFER_LABEL({ lifetime_end(lt); });
}

bool tasks__list_visit(DirectoryWalkEntry entry) {
    if (entry.level < 2) return true;
    if (entry.level > 2) {
        *entry.action = WALK_SKIP;
        return true;
    }

    StringView basename = sv_from_cstr(entry.path);
    StringView dirname = dirname_and_basename(&basename);

    Task task = {0};

    StringView huid_sv = get_basename(dirname);
    if (!tasks_parse_huid(huid_sv, &task.huid)) {
        log_error("Invalid HUID directory '" SV_FMT "'", SV_ARG(huid_sv));
        return false;
    }

    StringView contents = read_entire_file(entry.arena, entry.path);
    if (!tasks__parse_task(&contents, entry.path, &task)) {
        return false;
    }

    TaskTree *tree = entry.user_data;
    TaskTree_insert(entry.arena, tree, task);
    return true;
}

bool tasks_list(Arena *arena, const char *database, TaskTree *out) {
    return DIRECTORY_WALK(arena, database, tasks__list_visit,
                          {.user_data = out});
}

bool tasks__list_open_visit(DirectoryWalkEntry entry) {
    if (entry.level < 2) return true;
    if (entry.level > 2) {
        *entry.action = WALK_SKIP;
        return true;
    }

    StringView basename = sv_from_cstr(entry.path);
    StringView dirname = dirname_and_basename(&basename);

    Task task = {0};

    StringView huid_sv = get_basename(dirname);
    if (!tasks_parse_huid(huid_sv, &task.huid)) {
        log_error("Invalid HUID directory '" SV_FMT "'", SV_ARG(huid_sv));
        return false;
    }

    StringView contents = read_entire_file(entry.arena, entry.path);
    if (!tasks__parse_task(&contents, entry.path, &task)) {
        return false;
    }

    if (!task.is_open) return true;
    TaskOpen open = {
        .huid = task.huid, .priority = task.priority, .title = task.title};
    TaskOpenTree *tree = entry.user_data;
    TaskOpenTree_insert(entry.arena, tree, open);
    return true;
}

bool tasks_list_open(Arena *arena, const char *database, TaskOpenTree *out) {
    return DIRECTORY_WALK(arena, database, tasks__list_open_visit,
                          {.user_data = out});
}

#endif // TASKS_IMPLEMENTATION

#endif // TASKS_H_
