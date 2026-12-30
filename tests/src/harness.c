#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "manotete/tests/test_harness.h"

typedef struct test_context {
    int failure_count;
    bool temp_dir_ready;
    char temp_dir[512];
} test_context_t;

static test_context_t *context(void) {
    static test_context_t instance = {0};
    return &instance;
}

void mano_tests_fail(const char *file, int line, const char *expression) {
    ++context()->failure_count;
    fprintf(stderr, "  FAIL %s:%d: %s\n", file, line, expression);
}

int mano_tests_failure_count(void) { return context()->failure_count; }

void mano_tests_reset_failures(void) { context()->failure_count = 0; }

int mano_tests_string_equal(const char *expected, const char *actual) {
    if (expected == NULL || actual == NULL) {
        return expected == actual;
    }

    return strcmp(expected, actual) == 0;
}

unsigned long long mano_tests_now_ms(void) {
    struct timespec now;

    if (timespec_get(&now, TIME_UTC) != TIME_UTC) {
        return 0ULL;
    }

    return ((unsigned long long)now.tv_sec * 1000ULL) +
           ((unsigned long long)now.tv_nsec / 1000000ULL);
}

#if defined(_WIN32)
static const char *environment_text(const char *name, char *out,
                                    size_t capacity) {
    size_t required = 0U;

    if (getenv_s(&required, out, capacity, name) != 0 || required == 0U) {
        return NULL;
    }

    return out;
}
#endif

const char *mano_tests_temp_dir(void) {
    test_context_t *state = context();

    if (!state->temp_dir_ready) {
#if defined(_WIN32)
        char base_buffer[512] = {0};

        const char *base =
            environment_text("TEMP", base_buffer, sizeof base_buffer);

        if (base == NULL) {
            base = environment_text("TMPDIR", base_buffer, sizeof base_buffer);
        }
#else
        const char *base = getenv("TEMP");

        if (base == NULL) {
            base = getenv("TMPDIR");
        }
#endif

        if (base == NULL) {
            base = ".";
        }

        snprintf(state->temp_dir, sizeof(state->temp_dir),
                 "%s/manotete-tests-%lu", base, (unsigned long)time(NULL));

        state->temp_dir_ready = true;
    }

    return state->temp_dir;
}
