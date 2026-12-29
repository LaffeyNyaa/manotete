#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "manotete/tests/test_harness.h"

static int failure_count = 0;

void mano_tests_fail(const char *file, int line, const char *expression) {
    ++failure_count;
    fprintf(stderr, "  FAIL %s:%d: %s\n", file, line, expression);
}

int mano_tests_failure_count(void) { return failure_count; }

void mano_tests_reset_failures(void) { failure_count = 0; }

int mano_tests_string_equal(const char *expected, const char *actual) {
    if (expected == NULL || actual == NULL) {
        return expected == actual;
    }

    return strcmp(expected, actual) == 0;
}

unsigned long long mano_tests_now_ms(void) {
    return (unsigned long long)((double)clock() * 1000.0 / CLOCKS_PER_SEC);
}

const char *mano_tests_temp_dir(void) {
    static char buffer[512] = {0};

    if (buffer[0] == '\0') {
        const char *base = getenv("TEMP");

        if (base == NULL) {
            base = getenv("TMPDIR");
        }

        if (base == NULL) {
            base = ".";
        }

        snprintf(buffer, sizeof(buffer), "%s/manotete-tests-%lu", base,
                 (unsigned long)time(NULL));
    }

    return buffer;
}
