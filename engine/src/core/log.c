#include "manotete/engine/core/log.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/calendar.h"
#include "manotete/engine/core/format.h"
#include "manotete/engine/core/log_state.h"

const char *mano_log_level_name(mano_log_level_t level) {
    switch (level) {
    case MANO_LOG_LEVEL_INFO:
        return "INFO";
    case MANO_LOG_LEVEL_WARNING:
        return "WARN";
    case MANO_LOG_LEVEL_ERROR:
        return "ERROR";
    }

    return "INFO";
}

mano_log_calendar_t mano_log_now_calendar(void) {
    const Uint64 ticks = SDL_GetTicks();
    const time_t seconds = time(NULL);

    const mano_calendar_t calendar =
        mano_calendar_from_epoch_local((int64_t)seconds);

    mano_log_calendar_t result;
    result.year = calendar.year;
    result.month = calendar.month;
    result.day = calendar.day;
    result.hour = calendar.hour;
    result.minute = calendar.minute;
    result.second = calendar.second;
    result.millisecond = (int)(ticks % 1000U);
    return result;
}

void mano_log_write(mano_log_level_t level, const char *text, size_t size) {
    mano_log_state_t *state = mano_log_state_instance();

    if (state == NULL) {
        return;
    }

    mano_log_state_write(state, level, text, size);
}

void mano_log_close(void) {
    mano_log_state_t *state = mano_log_state_instance();

    if (state != NULL) {
        mano_log_state_close(state);
    }
}

// Logs a localized template rendered with `args`. A template without a line
// break is what the catalog always holds, so the body is written as one record.
static void write_localized(mano_log_level_t level, const char *key,
                            va_list args) {
    mano_log_state_t *state = mano_log_state_instance();

    if (state == NULL) {
        return;
    }

    const char *text = mano_log_state_localize(state, key, strlen(key));

    if (text == NULL) {
        mano_log_state_write(state, level, key, strlen(key));
        return;
    }

    va_list copy;
    va_copy(copy, args);
    const mano_text_result_t rendered = mano_format_render_va(text, copy);
    va_end(copy);

    if (rendered.status != MANO_OK || rendered.text == NULL) {
        mano_log_state_write(state, level, text, strlen(text));
        return;
    }

    mano_log_state_write(state, level, rendered.text, strlen(rendered.text));
    free(rendered.text);
}

void mano_log_message(mano_log_level_t level, const char *key) {
    mano_log_state_t *state = mano_log_state_instance();

    if (state == NULL) {
        return;
    }

    const char *text =
        key == NULL ? "" : mano_log_state_localize(state, key, strlen(key));

    mano_log_state_write(state, level, text, strlen(text));
}

void mano_log_message_args(mano_log_level_t level, const char *key, ...) {
    va_list args;
    va_start(args, key);
    write_localized(level, key, args);
    va_end(args);
}
