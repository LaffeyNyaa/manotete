#ifndef MANO_TESTS_TEST_HARNESS_H
#define MANO_TESTS_TEST_HARNESS_H

#include <stdio.h>
#include <stdlib.h>

/// One registered test case; the runner invokes it by name.
typedef struct mano_tests_case {
    const char *name;
    void (*run)(void);
} mano_tests_case_t;

/// Records a failed expectation and keeps running so one case reports every
/// failure it hits.
void mano_tests_fail(const char *file, int line, const char *expression);

/// @return Number of failures recorded by the running case.
int mano_tests_failure_count(void);

/// Clears the failure counter before a case runs.
void mano_tests_reset_failures(void);

#define MANO_CHECK(condition)                                                  \
    ((condition) ? (void)0 : mano_tests_fail(__FILE__, __LINE__, #condition))

#define MANO_REQUIRE(condition)                                                \
    do {                                                                       \
        if (!(condition)) {                                                    \
            mano_tests_fail(__FILE__, __LINE__, #condition);                   \
            return;                                                            \
        }                                                                      \
    } while (0)

#define MANO_CHECK_EQ_INT(expected, actual)                                    \
    MANO_CHECK((long long)(expected) == (long long)(actual))

#define MANO_CHECK_EQ_UINT(expected, actual)                                   \
    MANO_CHECK((unsigned long long)(expected) == (unsigned long long)(actual))

#define MANO_CHECK_EQ_STR(expected, actual)                                    \
    MANO_CHECK(mano_tests_string_equal((expected), (actual)))

#define MANO_CHECK_TIMED(limit_ms, ...)                                        \
    do {                                                                       \
        const unsigned long long start = mano_tests_now_ms();                  \
        __VA_ARGS__;                                                           \
        MANO_CHECK(mano_tests_now_ms() - start <                               \
                   (unsigned long long)(limit_ms));                            \
    } while (0)

/// @return True when both NUL-terminated strings hold the same bytes.
int mano_tests_string_equal(const char *expected, const char *actual);

/// @return Monotonic milliseconds since process start.
unsigned long long mano_tests_now_ms(void);

/// @return A per-case temporary directory path, created on first call; the
/// buffer stays valid until the next call.
const char *mano_tests_temp_dir(void);

#endif // MANO_TESTS_TEST_HARNESS_H
