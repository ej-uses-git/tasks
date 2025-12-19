#include <stdio.h>

#include "./tasks.h"

#include "../bookstore/flag.h"
#include "../bookstore/system.h"

global bool help;
global StringView log_level_sv;

void setup_global_flags(FlagContext *ctx);
void usage(FILE *stream, FlagContext *ctx);
bool print_help_and_exit(FlagContext *ctx);

bool tasks_new_command(Arena *arena, Args args);
bool tasks_update_command(Arena *arena, Args args);
bool tasks_list_command(Arena *arena, Args args);

int main(int argc, const char **argv) {
    Arena *arena = arena_new(MiB(1));

    FLAG_INIT(arena);

    setup_global_flags(NULL);

    if (!FLAG_PARSE_MAIN(arena, argc, argv)) {
        usage(stderr, NULL);
        FLAG_PRINT_ERROR(stderr);
        return 1;
    }

    if (print_help_and_exit(NULL)) {
        return 0;
    }

    Args args = FLAG_REST_ARGS();
    if (!args.count) {
        usage(stderr, NULL);
        fprintf(stderr, "ERROR: missing required argument <command>\n");
        return 1;
    }

    StringView command = args_get(args, 0);
    if (sv_eq(command, SV_FROM_LITERAL("new"))) {
        if (!tasks_new_command(arena, args)) return 1;
    } else if (sv_eq(command, SV_FROM_LITERAL("update"))) {
        if (!tasks_update_command(arena, args)) return 1;
    } else if (sv_eq(command, SV_FROM_LITERAL("list"))) {
        if (!tasks_list_command(arena, args)) return 1;
    } else {
        usage(stderr, NULL);
        fprintf(stderr, "ERROR: invalid command \"" SV_FMT "\"\n",
                SV_ARG(command));
        return 1;
    }

    return 0;
}

bool tasks_new_command(Arena *arena, Args args) {
    FlagContext *ctx = FLAG_NEW_CONTEXT(arena);

    StringView *title_flag = FLAG_STRING(
        "title",
        {.ctx = ctx,
         .description = "The title for the task.\n" PAD_DESCRIPTION
                        "If not specified, will be taken from STDIN.",
         .alias = "t"});
    // TODO: use FLAG_I32 once it exists
    u64 *priority = FLAG_U64("priority",
                             {.ctx = ctx,
                              .description = "The priority for the task.",
                              .alias = "p",
                              ._default = 1});
    setup_global_flags(ctx);

    if (!FLAG_PARSE(arena, args, {.ctx = ctx})) {
        usage(stderr, ctx);
        FLAG_PRINT_ERROR(stderr, ctx);
        return false;
    }

    if (print_help_and_exit(ctx)) return true;

    StringView title = *title_flag;
    if (!title.count) {
        printf("New task title: ");

        i32 cap = 1024;
        char *buf = arena_alloc(arena, cap * sizeof(char));
        fgets(buf, cap, stdin);
        if (ferror(stdin)) {
            log_error("Failed to read from STDIN: %s", strerror(errno));
            return false;
        }

        StringView sv = sv_from_cstr(buf);
        title = sv_cut_delimiter_end(&sv, '\n');

        if (!title.count) {
            log_error("No title specified");
            return false;
        }
    }

    char *database = tasks_find_database(arena, get_current_directory(arena));

    TaskNew task = {.title = title, .priority = *priority};

    HUID huid = {0};
    if (!tasks_new(arena, database, task, &huid)) return false;
    log_info("Wrote new task to '%s" SYSTEM_PATH_DELIMITER_STRING HUID_FMT
                 SYSTEM_PATH_DELIMITER_STRING SV_FMT "'",
             database, HUID_ARG(huid), SV_ARG(TASK_FILENAME));
    return true;
}

bool tasks_update_command(Arena *arena, Args args) {
    FlagContext *ctx = FLAG_NEW_CONTEXT(arena);

    StringView *huid_sv = FLAG_STRING(
        "huid",
        {.description = "The HUID of the task to update.\n" PAD_DESCRIPTION
                        "Required; must be in the format \"%Y%m%d-%H%M%S\".",
         .ctx = ctx});
    StringView *title = FLAG_STRING(
        "title",
        {.alias = "t", .description = "The new title to set.", .ctx = ctx});
    // TODO: use FLAG_I32 once it exists
    u64 *priority = FLAG_U64(
        "priority",
        {.alias = "p", .description = "The new priority to set.", .ctx = ctx});
    StringView *status_sv =
        FLAG_STRING("status",
                    {.alias = "s",
                     .description = "The new status to set.\n" PAD_DESCRIPTION
                                    "One of: \"OPEN\", \"CLOSED\"",
                     .ctx = ctx});
    setup_global_flags(ctx);

    if (!FLAG_PARSE(arena, args, {.ctx = ctx})) {
        usage(stderr, ctx);
        FLAG_PRINT_ERROR(stderr, ctx);
        return false;
    }

    if (print_help_and_exit(ctx)) return true;

    HUID huid = {0};
    StringView huid_flag_name = FLAG_NAME(huid_sv, ctx);
    if (!huid_sv->count) {
        usage(stderr, ctx);
        fprintf(stderr, "ERROR: missing flag -" SV_FMT "\n",
                SV_ARG(huid_flag_name));
        return false;
    }
    if (!tasks_parse_huid(*huid_sv, &huid)) {
        usage(stderr, ctx);
        fprintf(stderr, "ERROR: -" SV_FMT ": invalid HUID \"" SV_FMT "\"\n",
                SV_ARG(huid_flag_name), SV_ARG(*huid_sv));
        return false;
    }

    u64 update_mask = TASK_UPDATE_NONE;
    TaskUpdate task = {0};
    if (title->count) {
        update_mask |= TASK_UPDATE_TITLE;
        task.title = *title;
    }
    if (*priority) {
        update_mask |= TASK_UPDATE_PRIORITY;
        task.priority = *priority;
    }
    if (status_sv->count) {
        if (sv_eq(*status_sv, SV_FROM_LITERAL("OPEN"))) {
            task.is_open = true;
        } else if (sv_eq(*status_sv, SV_FROM_LITERAL("CLOSED"))) {
            task.is_open = false;
        } else {
            StringView flag_name = FLAG_NAME(status_sv, ctx);
            fprintf(stderr,
                    "ERROR: -" SV_FMT ": invalid option \"" SV_FMT "\"\n",
                    SV_ARG(flag_name), SV_ARG(*status_sv));
            return false;
        }
        update_mask |= TASK_UPDATE_IS_OPEN;
    }

    if (!update_mask) {
        fprintf(stderr, "ERROR: no update flags specified\n");
        return false;
    }

    char *database = tasks_find_database(arena, get_current_directory(arena));
    if (!tasks_update(arena, database, huid, task, update_mask)) return false;
    log_info("Updated task at '%s" SYSTEM_PATH_DELIMITER_STRING HUID_FMT
                 SYSTEM_PATH_DELIMITER_STRING SV_FMT "'",
             database, HUID_ARG(huid), SV_ARG(TASK_FILENAME));
    return true;
}

bool tasks_list_open_visit(TaskOpenTreeWalkEntry entry) {
    char *database = entry.user_data;
    printf(
        "%s" SYSTEM_PATH_DELIMITER_STRING HUID_FMT SYSTEM_PATH_DELIMITER_STRING
        "TASK.md: " SV_FMT "\n",
        database, HUID_ARG(entry.value.huid), SV_ARG(entry.value.title));
    return true;
}

bool tasks_list_open_visit_huid_only(TaskOpenTreeWalkEntry entry) {
    printf(HUID_FMT ": " SV_FMT "\n", HUID_ARG(entry.value.huid),
           SV_ARG(entry.value.title));
    return true;
}

bool tasks_list_visit(TaskTreeWalkEntry entry) {
    char *database = entry.user_data;
    printf(
        "%s" SYSTEM_PATH_DELIMITER_STRING HUID_FMT SYSTEM_PATH_DELIMITER_STRING
        "TASK.md: (%s) " SV_FMT "\n",
        database, HUID_ARG(entry.value.huid),
        entry.value.is_open ? "OPEN" : "CLOSED", SV_ARG(entry.value.title));
    return true;
}

bool tasks_list_visit_huid_only(TaskTreeWalkEntry entry) {
    printf(HUID_FMT ": (%s) " SV_FMT "\n", HUID_ARG(entry.value.huid),
           entry.value.is_open ? "OPEN" : "CLOSED", SV_ARG(entry.value.title));
    return true;
}

bool tasks_list_command(Arena *arena, Args args) {
    FlagContext *ctx = FLAG_NEW_CONTEXT(arena);

    bool *include_closed = FLAG_BOOL(
        "include-closed",
        {.alias = "c", .ctx = ctx, .description = "Also list closed tasks."});
    bool *huid_only = FLAG_BOOL(
        "huid-only",
        {.ctx = ctx,
         .description =
             "Only list the HUID for tasks, not their full file paths."});
    setup_global_flags(ctx);

    if (!FLAG_PARSE(arena, args, {.ctx = ctx})) {
        usage(stderr, ctx);
        FLAG_PRINT_ERROR(stderr, ctx);
        return false;
    }

    if (print_help_and_exit(ctx)) return true;

    char *database = tasks_find_database(arena, get_current_directory(arena));

    if (*include_closed) {
        TaskTree tree = TaskTree_new(arena, 128);
        if (!tasks_list(arena, database, &tree)) return false;
        if (!TaskTree_walk(arena, tree,
                           *huid_only ? tasks_list_visit_huid_only :
                                        tasks_list_visit,
                           database))
            return false;
    } else {
        TaskOpenTree tree = TaskOpenTree_new(arena, 128);
        if (!tasks_list_open(arena, database, &tree)) return false;
        if (!TaskOpenTree_walk(arena, tree,
                               *huid_only ? tasks_list_open_visit_huid_only :
                                            tasks_list_open_visit,
                               database))
            return false;
    }

    return true;
}

void setup_global_flags(FlagContext *ctx) {
    FLAG_BOOL("help",
              {.ctx = ctx,
               .alias = "h",
               .description = "Print this help information and exit.",
               .var = &help});
    FLAG_STRING(
        "log-level",
        {.ctx = ctx,
         .description =
             "Set the minimum log level.\n" PAD_DESCRIPTION
             "One of: \"TRACE\", \"DEBUG\", \"INFO\", \"WARN\", \"ERROR\"",
         ._default = SV_FROM_LITERAL("INFO"),
         .var = &log_level_sv});
}

void usage(FILE *stream, FlagContext *ctx) {
    StringView program_name = FLAG_GET_PROGRAM_NAME();

    if (!ctx) {
        fprintf(
            stream,
            "Usage: " SV_FMT " [options] <command>\n"
            "\n"
            "Manage HUID-based tasks.\n"
            "\n"
            // clang-format off
            "Commands:\n"
            PAD_NAME "new\n"
            PAD_DESCRIPTION "Create a new task.\n"
	    "\n"
            PAD_NAME "list\n"
            PAD_DESCRIPTION "List existing tasks.\n"
	    "\n"
            PAD_NAME "update\n"
            PAD_DESCRIPTION "Update an existing task.\n"
            // clang-format on
            "\n",
            SV_ARG(program_name));
    } else {
        StringView command_name = FLAG_GET_PROGRAM_NAME(ctx);
        fprintf(stream,
                "Usage: " SV_FMT " " SV_FMT " [options]\n"
                "\n",
                SV_ARG(program_name), SV_ARG(command_name));
    }

    fprintf(stream, "Options:\n");
    FLAG_PRINT_OPTIONS(stream, ctx);
}

bool print_help_and_exit(FlagContext *ctx) {
    if (sv_eq(log_level_sv, SV_FROM_LITERAL("ERROR"))) {
        min_log_level = LOG_ERROR;
    } else if (sv_eq(log_level_sv, SV_FROM_LITERAL("WARN"))) {
        min_log_level = LOG_WARN;
    } else if (sv_eq(log_level_sv, SV_FROM_LITERAL("INFO"))) {
        min_log_level = LOG_INFO;
    } else if (sv_eq(log_level_sv, SV_FROM_LITERAL("DEBUG"))) {
        min_log_level = LOG_DEBUG;
    } else if (sv_eq(log_level_sv, SV_FROM_LITERAL("TRACE"))) {
        min_log_level = LOG_TRACE;
    }

    if (help) usage(stdout, ctx);
    return help;
}
