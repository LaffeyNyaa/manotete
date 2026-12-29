#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "manotete/tests/test_harness.h"

extern const mano_tests_case_t mano_tests_cases[];
extern const size_t mano_tests_case_count;

static void isolate_log_directory(void) {
#if defined(_WIN32)
    _putenv_s("MANO_LOG_DIR", "c:/temp/manotete-test-logs");
#else
    setenv("MANO_LOG_DIR", "/tmp/manotete-test-logs", 1);
#endif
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
