#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/log_state.h"
#include "manotete/tests/test_harness.h"

static const char *stub_localizer(const char *key, size_t key_size,
                                  void *context) {
    (void)key;
    (void)key_size;
    return context;
}

static void check_levels_and_calendar(void) {
    MANO_CHECK(MANO_LOG_LEVEL_INFO < MANO_LOG_LEVEL_WARNING);
    MANO_CHECK(MANO_LOG_LEVEL_WARNING < MANO_LOG_LEVEL_ERROR);
    MANO_CHECK_EQ_STR("INFO", mano_log_level_name(MANO_LOG_LEVEL_INFO));
    MANO_CHECK_EQ_STR("WARN", mano_log_level_name(MANO_LOG_LEVEL_WARNING));
    MANO_CHECK_EQ_STR("ERROR", mano_log_level_name(MANO_LOG_LEVEL_ERROR));

    const mano_log_calendar_t stamp = mano_log_now_calendar();
    MANO_CHECK(stamp.year >= 2020);
    MANO_CHECK(stamp.month >= 1 && stamp.month <= 12);
    MANO_CHECK(stamp.day >= 1 && stamp.day <= 31);
    MANO_CHECK(stamp.hour >= 0 && stamp.hour <= 23);
    MANO_CHECK(stamp.minute >= 0 && stamp.minute <= 59);
    MANO_CHECK(stamp.second >= 0 && stamp.second <= 60);
    MANO_CHECK(stamp.millisecond >= 0 && stamp.millisecond <= 999);
}

static void check_localizer(void) {
    mano_log_state_t *state = mano_log_state_create();
    MANO_REQUIRE(state != NULL);

    MANO_CHECK(mano_log_state_localize(state, "logKey", 6U) == NULL);

    mano_log_state_set_localizer(state, stub_localizer,
                                 (void *)"translated text");

    MANO_CHECK_EQ_STR("translated text",
                      mano_log_state_localize(state, "logKey", 6U));

    mano_log_state_set_localizer(state, NULL, NULL);
    MANO_CHECK(mano_log_state_localize(state, "logKey", 6U) == NULL);
    MANO_CHECK(mano_log_state_localize(NULL, "logKey", 6U) == NULL);

    mano_log_state_destroy(state);
    mano_log_state_destroy(NULL);
}

static void check_write_only(void) {
    // Closing the file first keeps these console-only: no disk I/O.
    mano_log_state_t *state = mano_log_state_create();
    MANO_REQUIRE(state != NULL);
    mano_log_state_close(state);

    mano_log_state_write(state, MANO_LOG_LEVEL_INFO, "first line\nsecond line",
                         22U);

    mano_log_state_write(state, MANO_LOG_LEVEL_WARNING, "a\r\nb\r\n\r\n", 9U);
    mano_log_state_write(state, MANO_LOG_LEVEL_INFO, NULL, 0U);
    mano_log_state_write(NULL, MANO_LOG_LEVEL_ERROR, "ignored", 7U);
    mano_log_state_close(NULL);
    mano_log_state_destroy(state);
}

void mano_tests_log(void) {
    check_levels_and_calendar();
    check_localizer();
    check_write_only();
}
