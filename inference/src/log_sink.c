#include "manotete/inference/log_sink.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// The callback the game installed and the context handed back to it. The
// module forwards from the thread that runs a load, and the game installs the
// callback once before that, so the two fields need no lock.
struct mano_log_sink {
    mano_log_callback_t callback;
    void *userdata;
};

mano_log_sink_t *mano_log_sink_instance(void) {
    static mano_log_sink_t sink;
    return &sink;
}

void mano_log_sink_install(mano_log_sink_t *sink, mano_log_callback_t callback,
                           void *userdata) {
    if (sink == NULL) {
        return;
    }

    sink->callback = callback;
    sink->userdata = userdata;
}

// Copies the borrowed text into one NUL-terminated block, because the callback
// receives a C string and nothing in the module keeps a terminator alive.
static char *copy_text(const char *text, size_t text_size) {
    if (text == NULL || text_size == 0U) {
        return NULL;
    }

    if (text_size == SIZE_MAX) {
        return NULL;
    }

    char *copy = malloc(text_size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, text_size);
    copy[text_size] = '\0';
    return copy;
}

static void dispatch(const mano_log_sink_t *sink, mano_log_level_t level,
                     mano_log_stage_t stage, int64_t first, int64_t second,
                     int64_t third, const char *text, size_t text_size) {
    if (sink->callback == NULL) {
        return;
    }

    char *copy = copy_text(text, text_size);

    // A record that cannot be materialised is dropped rather than reported
    // without the path it carries.
    if (text != NULL && text_size != 0U && copy == NULL) {
        return;
    }

    sink->callback(sink->userdata, level, stage, first, second, third, copy);
    free(copy);
}

void mano_log_sink_record(mano_log_sink_t *sink, mano_log_level_t level,
                          mano_log_stage_t stage) {
    if (sink == NULL) {
        return;
    }

    dispatch(sink, level, stage, 0, 0, 0, NULL, 0U);
}

void mano_log_sink_record_text(mano_log_sink_t *sink, mano_log_level_t level,
                               mano_log_stage_t stage, const char *text,
                               size_t text_size) {
    if (sink == NULL) {
        return;
    }

    dispatch(sink, level, stage, 0, 0, 0, text, text_size);
}

void mano_log_sink_record_values(mano_log_sink_t *sink, mano_log_level_t level,
                                 mano_log_stage_t stage, int64_t first,
                                 int64_t second, int64_t third) {
    if (sink == NULL) {
        return;
    }

    dispatch(sink, level, stage, first, second, third, NULL, 0U);
}

void mano_log_sink_elapsed(mano_log_sink_t *sink, mano_log_level_t level,
                           mano_log_stage_t stage, uint64_t start_ms) {
    if (sink == NULL) {
        return;
    }

    const uint64_t now = mano_log_sink_now_ms();

    // A clock that stepped backwards would wrap the unsigned difference into a
    // huge number, so the elapsed time is clamped at zero.
    const uint64_t elapsed = now >= start_ms ? now - start_ms : 0U;

    dispatch(sink, level, stage, (int64_t)elapsed, 0, 0, NULL, 0U);
}

uint64_t mano_log_sink_now_ms(void) {
    struct timespec now;

    if (timespec_get(&now, TIME_UTC) != TIME_UTC) {
        return 0U;
    }

    // TIME_UTC reports the wall clock, and the elapsed record only needs a
    // difference between two reads, which the wall clock provides as long as
    // no step happens between them.
    return (uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U;
}
