#define BOOKSTORE_IMPLEMENTATION

#include "./bookstore/build.h"
#include "./bookstore/command.h"
#include "./bookstore/system.h"

#define SRC_DIR(f)   "src" SYSTEM_PATH_DELIMITER_STRING f
#define BUILD_DIR(f) "build" SYSTEM_PATH_DELIMITER_STRING f

int main(int argc, const char **argv) {
    min_log_level = LOG_DEBUG;

    Arena *arena = arena_new(MiB(1));

    SELF_REBUILD(arena, argc, argv);

    if (!make_directory(BUILD_DIR(""), false)) return 1;

    Command cmd = command_new(arena, 128);

    COMMAND_CC(&cmd);
    COMMAND_COMPILE_FLAGS_TXT(arena, &cmd);
    COMMAND_CC_FLAGS(&cmd);
    COMMAND_CC_DEBUG_INFO(&cmd);
    COMMAND_CC_ADDRESS_SANITIZE(&cmd);
    COMMAND_CC_INPUTS(&cmd, SRC_DIR("main.c"));
    COMMAND_CC_OUTPUT(arena, &cmd, BUILD_DIR("main"));

    if (!COMMAND_RUN(arena, &cmd)) return 1;

    return 0;
}
