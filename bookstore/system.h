/* system.h */
/* System utilities on Windows and POSIX */

/* Based heavily on nob.h by Rexim (https://github.com/tsoding/nob.h) */

#ifndef SYSTEM_H_
#define SYSTEM_H_

#include "./arena.h"
#include "./basic.h"
#include "./string.h"
#include "array.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define _WINUSER_
#define _WINGDI_
#define _IMM_
#define _WINCON_
#include <windows.h>

#include <direct.h>
#include <io.h>
#include <shellapi.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif // _WIN32

// This is the typical maximum path length (without NUL character) for Linux,
// though it may be longer and could possibly vary file-to-file; for Windows,
// it's typically 260 bytes but this could be modified by Registry settings.
//
// I think it's acceptable not to support file paths longer than this; if you
// need longer paths for some reason, feel free to hack around with this, and
// possibly submit a pull request!
#define SYSTEM_PATH_MAX 4096

#ifdef _WIN32
#define SYSTEM_PATH_DELIMITER        '\\'
#define SYSTEM_PATH_DELIMITER_STRING "\\"
#else
#define SYSTEM_PATH_DELIMITER        '/'
#define SYSTEM_PATH_DELIMITER_STRING "/"
#endif // _WIN32

// An enumeration of possible filetypes to handle. Typically, functions that
// read this from the filesystem will return `-1` if the file could not be
// read.
typedef enum {
    // A regular, non-directory file.
    FILE_TYPE_REGULAR,
    // A directory.
    FILE_TYPE_DIRECTORY,
    // A symbolic link.
    FILE_TYPE_SYMLINK,
    // Some other valid filetype.
    FILE_TYPE_OTHER,
} FileType;

// An action to take when walking a directory.
typedef enum {
    // Continue walking the rest of the children of this directory.
    WALK_CONT,
    // Skip the rest of the children of this directory.
    WALK_SKIP,
    // Stop walking; skip the rest of the children of this directory and the
    // rest of the children of any directories which are in the middle of being
    // recursively walked.
    WALK_STOP,
} WalkAction;

// The entry passed to the `visit` callback for `DIRECTORY_WALK`.
typedef struct {
    // The arena that was used to allocate information about this entry; can be
    // used to make allocations in the `visit` callback itself. If the allocated
    // memory does not need to live beyond the callback, consider using a
    // `Lifetime`.
    Arena *arena;
    // The `user_data` passed to `DIRECTORY_WALK`.
    void *user_data;
    // The path of the entry, as a C-string (NUL-terminated list of characters).
    const char *path;
    // A pointer to a `WalkAction`, which will be checked after visiting this
    // entry. Set this to `WALK_SKIP` to skip the rest of the entries in this
    // directory, or to `WALK_STOP` to halt walking altogether.
    WalkAction *action;
    // The level at which this entry sits, relative to the root directory which
    // was initially walked. The root itself is passed with a `level` of `0`.
    u32 level;
    // The filetype of this entry.
    FileType type;
    // Whether this is the first entry of this `level` to be visited for this
    // directory.
    bool first;
} DirectoryWalkEntry;

// The struct of possible options to pass to `DIRECTORY_WALK`.
typedef struct {
    // Pointer to data which will be passed along to the `visit` callback.
    void *user_data;
    // Whether to visit entries in post-order traversal; first visiting the
    // deepest nodes and then back up, instead of starting with the shallowest
    // nodes.
    bool post_order;
} DirectoryWalkOpt;

// The type of the `visit` callback passed to `DIRECTORY_WALK`.
typedef bool (*DirectoryWalkVisitCallback)(DirectoryWalkEntry entry);

// A filepath, which is just a C-string (NUL-terminated list of characters).
typedef const char *FilePath;
// A dynamic array of file paths.
ARRAY_TYPEDEF(FilePath, FilePaths);
ARRAY_DECLARE_PREFIX(FilePath, FilePaths, file_paths);
// An empty array of file paths.
#define FILE_PATHS_EMPTY (FilePaths){0}
// Create a file paths array on the stack, from the following list of C-strings
// (NUL-terminated lists of characters).
#define FILE_PATHS_LITERAL(...)                                                \
    (FilePaths) {                                                              \
        .items = (FilePath[]){__VA_ARGS__},                                    \
        .count = sizeof((FilePath[]){__VA_ARGS__}) / sizeof(FilePath),         \
    }
// Append multiple paths to a `FilePaths` array.
#define FILE_PATHS_APPEND(paths, ...)                                          \
    file_paths_append(paths, (FilePath[]){__VA_ARGS__},                        \
                      sizeof((FilePath[]){__VA_ARGS__}) / sizeof(FilePath))

// Split a `StringView` of a filepath into the base-name (the section after the
// last path separator) and directory name (the section before it). Returns the
// `dirname` and updates the parameter to point to the base-name.
StringView dirname_and_basename(StringView *basename);
// Get the base-name of a filepath (the section after the last path separator).
// If you need both the base-name and the directory name, use
// `dirname_and_basename`.
StringView get_basename(StringView path);
// Get the directory name of a filepath (the section before the last path
// separator). If you need both the base-name and the directory name, use
// `dirname_and_basename`.
StringView get_dirname(StringView path);
// Get the path of the current working directory as a C-string (NUL-terminated
// list of characters). Uses `arena` to allocate the memory for the string's
// buffer.
char *get_current_directory(Arena *arena);
// Get the type of the file at `path`. Returns a negative number if the file
// is invalid or doesn't exist.
FileType get_file_type(const char *path);
// Delete the file at `path`.
//
// Logs an error and returns `false` if some error occurs.
bool delete_file(const char *path);
// Write `contents` into the file at `path`.
//
// Logs an error and returns `false` if some error occurs.
bool write_file(const char *path, StringView contents);
// Get the position in the file of a `FILE` pointer as an `i64`.
i64 get_file_position(FILE *f);
// Read the entirety of the file at `path` into a `StringView`. Uses `arena` to
// allocate the memory for the string.
//
// Logs an error and returns `SV_INVALID`, which has a negative count, in case
// of an error.
StringView read_entire_file(Arena *arena, const char *path);
// Copy the file at `src` into `dest`. Uses `arena` to create a `Lifetime`,
// which is then used to allocate a temporary buffer for reading chunks from
// `src` and writing them to `dest`, when not on Windows.
bool copy_file(Arena *arena, const char *src, const char *dest);
// Rename the file at `path` to be at `new_path`.
//
// Logs an error and returns `false` if some error occurs.
bool rename_file(const char *path, const char *new_path);
// Create a directory at `path`. If `fail_if_exists` is `false`, ignores
// `EEXIST` errors.
//
// Logs an error and returns `false` if some error occurs.
bool make_directory(const char *path, bool fail_if_exists);
// Create a directory at `path`, recursively creating all necessary parent
// directories. Uses `arena` to create a `Lifetime`, which is then used to
// allocate a temporary buffer for separating the path into C-strings
// (NUL-terminated lists of characters).
//
// Logs an error and returns `false` if some error occurs.
bool make_directory_recursively(Arena *arena, const char *path);
// Walk the directory `root` and its children, calling `visit` on each one. Uses
// `arena` to allocate the memory to render the path strings onto, and passes it
// along to `visit` within each entry so it can make its own allocations easily.
// If `visit` doesn't do any allocations, consider using a `Lifetime` so the
// memory is deallocated after walking is finished.
//
// You can pass the `user_data` option to specify the data passed to the `visit`
// callback. You can also pass the `post_order` option to traverse the entries
// in post-order instead of depth-first, going to the deepest entries first and
// then back up the tree.
//
// Logs an error and returns `false` if some error occurs, or if `visit` returns
// `false` for any of the entries.
#define DIRECTORY_WALK(arena, root, cb, ...)                                   \
    directory_walk_opt(arena, root, cb,                                        \
                       (WRAPPER(DirectoryWalkOpt){__VA_ARGS__}).wrapper)
bool directory_walk_opt(Arena *arena, const char *root,
                        DirectoryWalkVisitCallback visit, DirectoryWalkOpt opt);
// List the files in the directory `path` into `out`. Uses `arena` to allocate
// the memory for the file paths.
//
// Logs an error and returns `false` if some error occurs.
bool list_directory(Arena *arena, const char *path, FilePaths *out);
// Recursively copies the contents of the directory `src` to the directory
// `dest`, creating it if it doesn't exist. Uses `arena` to create a `Lifetime`,
// which is then used to allocate the memory for file paths and temporary buffer
// for copying file contents.
//
// Logs an error and returns `false` if some error occurs.
bool copy_directory_recursively(Arena *arena, const char *src,
                                const char *dest);
// Deletes the directory `path` and all of its contents. Uses `arena` to create
// a `Lifetime`, which is then used to allocate the memory for file paths.
//
// Logs an error and returns `false` if some error occurs.
bool delete_directory_recursively(Arena *arena, const char *path);

#ifdef BOOKSTORE_IMPLEMENTATION

ARRAY_DEFINE_PREFIX(FilePath, FilePaths, file_paths)

#ifdef _WIN32

// Base on https://stackoverflow.com/a/75644008
// > .NET Core uses `4096 * sizeof(WCHAR)` buffer on stack for `FormatMessageW`
// call. And... that's it.
// >
// >
// https://github.com/dotnet/runtime/blob/3b63eb1346f1ddbc921374a5108d025662fb5ffd/src/coreclr/utilcode/posterror.cpp#L264-L265
#ifndef WIN32_ERR_MSG_SIZE
#define WIN32_ERR_MSG_SIZE (4 * 1024)
#endif // WIN32_ERR_MSG_SIZE

char *system__win32_error_message(DWORD err) {
    persist char win_32_err_msg[WIN32_ERR_MSG_SIZE] = {0};
    DWORD err_msg_size = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, err,
        LANG_USER_DEFAULT, win_32_err_msg, WIN32_ERR_MSG_SIZE, NULL);

    if (err_msg_size == 0) {
        if (GetLastError() != ERROR_MR_MID_NOT_FOUND) {
            if (sprintf(win_32_err_msg, "Could not get error message for 0x%lX",
                        err) > 0) {
                return (char *)&win_32_err_msg;
            } else {
                return NULL;
            }
        } else {
            if (sprintf(win_32_err_msg, "Invalid Windows Error code (0x%lX)",
                        err) > 0) {
                return (char *)&win_32_err_msg;
            } else {
                return NULL;
            }
        }
    }

    while (err_msg_size > 1 && isspace(win_32_err_msg[err_msg_size - 1])) {
        win_32_err_msg[--err_msg_size] = '\0';
    }

    return win_32_err_msg;
}
#endif // _WIN32

StringView dirname_and_basename(StringView *basename) {
    return sv_cut_delimiter_end(basename, SYSTEM_PATH_DELIMITER);
}

StringView get_basename(StringView path) {
    dirname_and_basename(&path);
    return path;
}

StringView get_dirname(StringView path) {
    return dirname_and_basename(&path);
}

char *get_current_directory(Arena *arena) {
#ifdef _WIN32
    DWORD nBufferLength = GetCurrentDirectory(0, NULL);
    if (nBufferLength == 0) {
        log_error("Failed to get current directory: %s",
                  system__win32_error_message(GetLastError()));
        return NULL;
    }

    char *buffer = (char *)arena_alloc(arena, nBufferLength);
    if (GetCurrentDirectory(nBufferLength, buffer) == 0) {
        log_error("Failed to get current directory: %s",
                  system__win32_error_message(GetLastError()));
        return NULL;
    }

    return buffer;
#else
    char *buffer = (char *)arena_alloc(arena, SYSTEM_PATH_MAX);
    if (getcwd(buffer, SYSTEM_PATH_MAX) == NULL) {
        log_error("Failed to get current directory: %s", strerror(errno));
        return NULL;
    }

    return buffer;
#endif // _WIN32
}

FileType get_file_type(const char *path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        log_error("Failed to get attributes of '%s': %s", path,
                  system__win32_error_message(GetLastError()));
        return -1;
    }

    if (attr & FILE_ATTRIBUTE_DIRECTORY) return FILE_TYPE_DIRECTORY;
    // TODO: detect symlinks on Windows (whatever that means on Windows anyway)
    return FILE_TYPE_REGULAR;
#else
    struct stat statbuf;
    if (lstat(path, &statbuf) < 0) {
        log_error("Failed to stat '%s': %s", path, strerror(errno));
        return -1;
    }

    if (S_ISREG(statbuf.st_mode)) return FILE_TYPE_REGULAR;
    if (S_ISDIR(statbuf.st_mode)) return FILE_TYPE_DIRECTORY;
    if (S_ISLNK(statbuf.st_mode)) return FILE_TYPE_SYMLINK;
    return FILE_TYPE_OTHER;
#endif // _WIN32
}

bool delete_file(const char *path) {
#ifdef _WIN32
    if (!DeleteFileA(path)) {
        log_error("Failed to delete file '%s': %s", path,
                  system__win32_error_message(GetLastError()));
        return false;
    }
#else
    if (remove(path) < 0) {
        log_error("Failed to delete file '%s': %s", path, strerror(errno));
        return false;
    }
#endif // _WIN32
    log_debug("Deleted '%s'", path);
    return true;
}

bool write_file(const char *path, StringView contents) {
    DEFER_SETUP(bool, true);

    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        log_error("Failed to open '%s' for writing: %s", path, strerror(errno));
        DEFER_RETURN(false);
    }

    size_t n = fwrite(contents.data, 1, contents.count, f);
    if ((i32)n < contents.count) {
        log_error("Failed to write into '%s': %s", path, strerror(errno));
        DEFER_RETURN(false);
    }

    DEFER_LABEL({
        if (f) fclose(f);
    });
}

i64 get_file_position(FILE *f) {
#ifdef _WIN32
    return _ftelli64(f);
#else
    return ftell(f);
#endif // _WIN32
}

StringView read_entire_file(Arena *arena, const char *path) {
    DEFER_SETUP(StringView, SV_INVALID);

    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        log_error("Failed to open '%s' for reading: %s", path, strerror(errno));
        DEFER_RETURN(SV_INVALID);
    }

    if (fseek(f, 0, SEEK_END) < 0) {
        log_error("Failed to read '%s': %s", path, strerror(errno));
        DEFER_RETURN(SV_INVALID);
    }

    i64 file_size = get_file_position(f);

    if (file_size < 0) {
        log_error("Failed to read '%s': %s", path, strerror(errno));
        DEFER_RETURN(SV_INVALID);
    }

    if (fseek(f, 0, SEEK_SET) < 0) {
        log_error("Failed to read '%s': %s", path, strerror(errno));
        DEFER_RETURN(SV_INVALID);
    }

    StringBuilder sb = sb_new(arena, file_size);
    fread(sb.items, file_size, 1, f);
    if (ferror(f)) {
        log_error("Failed to read '%s': %s", path, strerror(errno));
        DEFER_RETURN(SV_INVALID);
    }
    sb.count = file_size;

    DEFER_RETURN(sb_to_sv(sb));

    DEFER_LABEL({
        if (f) fclose(f);
    });
}

bool copy_file(Arena *arena, const char *src, const char *dest) {
#ifdef _WIN32
    if (!CopyFile(src, dest, false)) {
        log_error("Failed copy '%s' to '%s': %s", src, dest,
                  system__win32_error_message(GetLastError()));
        return false;
    }
    log_debug("Copied '%s' to '%s'", src, dest);
    return true;
#else
    DEFER_SETUP(bool, false);

    i32 src_fd = -1, dest_fd = -1;
    Lifetime lt = lifetime_begin(arena);

    src_fd = open(src, O_RDONLY);
    if (src_fd < 0) {
        log_error("Failed to open '%s' for reading: %s", src, strerror(errno));
        DEFER_RETURN(false);
    }

    struct stat src_stat;
    if (fstat(src_fd, &src_stat) < 0) {
        log_error("Failed to stat '%s': %s", src, strerror(errno));
        DEFER_RETURN(false);
    }

    dest_fd = open(dest, O_CREAT | O_TRUNC | O_WRONLY, src_stat.st_mode);
    if (dest_fd < 0) {
        log_error("Failed to open '%s' for writing: %s", dest, strerror(errno));
        DEFER_RETURN(false);
    }

    size_t buf_size = KiB(32);
    void *buf = arena_alloc(lt.arena, buf_size);
    while (true) {
        ssize_t n = read(src_fd, buf, buf_size);
        if (n == 0) break;
        if (n < 0) {
            log_error("Failed to read from '%s': %s", src, strerror(errno));
            DEFER_RETURN(false);
        }
        char *buf_temp = buf;
        while (n > 0) {
            ssize_t m = write(dest_fd, buf_temp, n);
            if (m < 0) {
                log_error("Failed to write to '%s': %s", dest, strerror(errno));
                DEFER_RETURN(false);
            }
            n -= m;
            buf_temp += m;
        }
    }

    log_debug("Copied '%s' to '%s'", src, dest);

    DEFER_LABEL({
        if (src_fd >= 0) close(src_fd);
        if (dest_fd >= 0) close(dest_fd);
        lifetime_end(lt);
    });
#endif // _WIN32
}

bool rename_file(const char *path, const char *new_path) {
#ifdef _WIN32
    if (!MoveFileEx(path, new_path, MOVEFILE_REPLACE_EXISTING)) {
        log_error("Failed to rename '%s' to '%s': %s", path, new_path,
                  system__win32_error_message(GetLastError()));
        return false;
    }
#else
    if (rename(path, new_path) < 0) {
        log_error("Failed to rename '%s' to '%s': %s", path, new_path,
                  strerror(errno));
        return false;
    }
#endif // _WIN32
    log_debug("Renamed '%s' to '%s'", path, new_path);
    return true;
}

bool make_directory(const char *path, bool fail_if_exists) {
#ifdef _WIN32
    int result = _mkdir(path);
#else
    int result = mkdir(path, 0755);
#endif // _WIN32

    if (result < 0) {
        if (errno == EEXIST && !fail_if_exists) {
            log_debug("Directory '%s' already exists", path);
            return true;
        }
        log_error("Failed to create directory '%s': %s", path, strerror(errno));
        return false;
    }

    log_debug("Created directory '%s'", path);
    return true;
}

bool make_directory_recursively(Arena *arena, const char *path) {
    DEFER_SETUP(bool, true);

    Lifetime lt = lifetime_begin(arena);

    StringView sv = sv_from_cstr(path);
    StringBuilder sb = sb_new(lt.arena, sv.count + 1);

    while (sv.count) {
        StringView part = sv_cut_delimiter(&sv, SYSTEM_PATH_DELIMITER);
        if (!part.count) continue;

        if (sb.count) {
            sb_pop(&sb);
            sb_push(&sb, SYSTEM_PATH_DELIMITER);
            sb_append_sv(&sb, part);
            sb_push_null(&sb);
        } else {
            sb_append_sv(&sb, part);
            sb_push_null(&sb);
        }

        if (!make_directory(sb.items, false)) DEFER_RETURN(false);
    }

    DEFER_LABEL({ lifetime_end(lt); });
}

// NOTE: `path` here has a NUL character at the end of it, so `path->items` can
// be used as a C-string.
bool system__directory_walk_opt_impl(Arena *arena, StringBuilder *path,
                                     DirectoryWalkVisitCallback visit,
                                     DirectoryWalkOpt opt, u32 level,
                                     bool *stop, bool first_on_level) {
    DEFER_SETUP(bool, true);

#ifdef _WIN32
    WIN32_FIND_DATA data;
    HANDLE hFind = INVALID_HANDLE_VALUE;
#else
    DIR *dir = NULL;
#endif // _WIN32

    FileType type = get_file_type(path->items);
    if (type < 0) DEFER_RETURN(false);

    WalkAction action = WALK_CONT;
    DirectoryWalkEntry entry = {
        .arena = arena,
        .user_data = opt.user_data,
        .path = path->items,
        .type = type,
        .level = level,
        .action = &action,
        .first = first_on_level,
    };

    if (!opt.post_order) {
        if (!visit(entry)) DEFER_RETURN(false);

        switch (action) {
        case WALK_CONT: break;
        case WALK_STOP: *stop = true; DEFER_RETURN(true);
        case WALK_SKIP: DEFER_RETURN(true);
        }
    }

    if (type != FILE_TYPE_DIRECTORY) {
        if (opt.post_order && !visit(entry)) DEFER_RETURN(false);
        DEFER_RETURN(true);
    }

#ifdef _WIN32
    Lifetime lt = lifetime_begin(arena);
    char *buffer = arena_sprintf(lt.arena, "%s\\*", path->items);
    hFind = FindFirstFile(buffer, &data);
    lifetime_end(lt);

    if (hFind == INVALID_HANDLE_VALUE) {
        log_error("Failed to open directory '%s': %s", path->items,
                  system__win32_error_message(GetLastError()));
        DEFER_RETURN(false);
    }
#else
    dir = opendir(path->items);
    if (dir == NULL) {
        log_error("Failed to open directory '%s': %s", path->items,
                  strerror(errno));
        DEFER_RETURN(false);
    }
#endif // _WIN32

    // Mark before the NUL character
    i32 mark = path->count - 1;

    bool first = true;
#ifdef _WIN32
    for (;;) {
        const char *name = data.cFileName;
#else
    errno = 0;
    struct dirent *ent = readdir(dir);
    while (ent != NULL) {
        const char *name = ent->d_name;
#endif // _WIN32
        i32 name_length = strlen(name);
        bool is_default = (name_length == 1 && name[0] == '.') ||
            (name_length == 2 && name[0] == '.' && name[1] == '.');
        if (!is_default) {
            // Go back to the end of the directory's path
            path->count = mark;
            if (sb_get(*path, -1) != SYSTEM_PATH_DELIMITER)
                sb_push(path, SYSTEM_PATH_DELIMITER);
            sb_append(path, name, name_length);
            sb_push_null(path);
            if (!system__directory_walk_opt_impl(arena, path, visit, opt,
                                                 level + 1, stop, first)) {
                DEFER_RETURN(false);
            }
            if (*stop) DEFER_RETURN(true);
            first = false;
        }

#ifdef _WIN32
        if (!FindNextFile(hFind, &data)) {
            if (GetLastError() == ERROR_NO_MORE_FILES) DEFER_RETURN(true);
            log_error("Failed to read directory '%s': %s", path->items,
                      system__win32_error_message(GetLastError()));
            DEFER_RETURN(false);
        }
#else
        ent = readdir(dir);
#endif // _WIN32
    }
    path->count = mark;
    sb_push_null(path);

#ifdef _WIN32
#else
    if (errno != 0) {
        log_error("Failed to read directory '%s': %s", path->items,
                  strerror(errno));
        DEFER_RETURN(false);
    }
#endif // _WIN32

    if (opt.post_order) {
        if (!visit(entry)) DEFER_RETURN(false);

        if (action == WALK_STOP) *stop = true;
    }

#ifdef _WIN32
    DEFER_LABEL({ FindClose(hFind); });
#else
    DEFER_LABEL({
        if (dir) closedir(dir);
    });
#endif // _WIN32
}

bool directory_walk_opt(Arena *arena, const char *root,
                        DirectoryWalkVisitCallback visit,
                        DirectoryWalkOpt opt) {
    bool stop = false;

    StringBuilder path = sb_new(arena, SYSTEM_PATH_MAX);
    sb_append_cstr(&path, root);
    sb_push_null(&path);

    bool result = system__directory_walk_opt_impl(arena, &path, visit, opt, 0,
                                                  &stop, true);

    return result;
}

bool system__list_directory_visit(DirectoryWalkEntry entry) {
    if (entry.level == 1) {
        FilePaths *paths = entry.user_data;
        file_paths_push(paths, arena_clone_cstr(entry.arena, entry.path));
    } else if (entry.level > 1) {
        *entry.action = WALK_SKIP;
    }
    return true;
}

bool list_directory(Arena *arena, const char *path, FilePaths *out) {
    return DIRECTORY_WALK(arena, path, system__list_directory_visit,
                          {.user_data = out});
}

typedef struct {
    const char *src;
    const char *dest;
} System__CopyDirectoryRecursivelyData;

bool system__copy_directory_recursively_visit(DirectoryWalkEntry entry) {
    DEFER_SETUP(bool, true);

    System__CopyDirectoryRecursivelyData *data = entry.user_data;

    if (entry.level == 0) {
        return make_directory(data->dest, false);
    }

    StringView shared_path = sv_from_cstr(entry.path);
    if (!sv_strip_prefix(&shared_path, sv_from_cstr(data->src))) return false;

    StringView dest = sv_from_cstr(data->dest);
    bool needs_delimiter = sv_get(dest, -1) != SYSTEM_PATH_DELIMITER;

    Lifetime lt = lifetime_begin(entry.arena);
    StringBuilder path =
        sb_new(lt.arena, dest.count + shared_path.count + needs_delimiter + 1);
    sb_append_sv(&path, dest);
    if (needs_delimiter) sb_push(&path, SYSTEM_PATH_DELIMITER);
    sb_append_sv(&path, shared_path);
    sb_push_null(&path);

    switch (entry.type) {
    case FILE_TYPE_DIRECTORY: DEFER_RETURN(make_directory(path.items, false));
    case FILE_TYPE_REGULAR:
        DEFER_RETURN(copy_file(entry.arena, entry.path, path.items));
    case FILE_TYPE_SYMLINK: TODO("FILE_TYPE_SYMLINK"); DEFER_RETURN(false);
    case FILE_TYPE_OTHER:
        log_error("Unsupported file type for '%s'", entry.path);
        DEFER_RETURN(false);
    }

    DEFER_LABEL({ lifetime_end(lt); });
}

bool copy_directory_recursively(Arena *arena, const char *src,
                                const char *dest) {
    Lifetime lt = lifetime_begin(arena);
    System__CopyDirectoryRecursivelyData user_data = {.dest = dest, .src = src};
    bool result =
        DIRECTORY_WALK(lt.arena, src, system__copy_directory_recursively_visit,
                       {.user_data = &user_data});
    lifetime_end(lt);
    return result;
}

bool system__delete_directory_recursively_visit(DirectoryWalkEntry entry) {
    return delete_file(entry.path);
}

bool delete_directory_recursively(Arena *arena, const char *path) {
    Lifetime lt = lifetime_begin(arena);
    bool result =
        DIRECTORY_WALK(arena, path, system__delete_directory_recursively_visit,
                       {.post_order = true});
    lifetime_end(lt);
    return result;
}

#endif // BOOKSTORE_IMPLEMENTATION

#endif // SYSTEM_H_
