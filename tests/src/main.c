#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/tests/test_harness.h"

extern const mano_tests_case_t mano_tests_cases[];
extern const size_t mano_tests_case_count;

static void isolate_log_directory(void) {
#if defined(_WIN32)
    const char *path = "c:/temp/manotete-test-logs";
#else
    const char *path = "/tmp/manotete-test-logs";
#endif

    // SDL owns the process environment the log sink reads, so its setter
    // replaces the platform-specific POSIX and CRT calls.
    (void)SDL_setenv_unsafe("MANO_LOG_DIR", path, 1);
}

int main(int argc, char **argv) {
    isolate_log_directory();

    if (argc < 2) {
        fprintf(stderr, "usage: %s <case>|--list\n", argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "--list") == 0) {
        for (size_t index = 0U; index < mano_tests_case_count; ++index) {
            printf("%s\n", mano_tests_cases[index].name);
        }

        return 0;
    }

    for (size_t index = 0U; index < mano_tests_case_count; ++index) {
        if (strcmp(mano_tests_cases[index].name, argv[1]) != 0) {
            continue;
        }

        mano_tests_reset_failures();
        mano_tests_cases[index].run();

        if (mano_tests_failure_count() != 0) {
            fprintf(stderr, "case %s failed (%d checks)\n", argv[1],
                    mano_tests_failure_count());

            return 1;
        }

        return 0;
    }

    fprintf(stderr, "unknown case: %s\n", argv[1]);
    return 2;
}
