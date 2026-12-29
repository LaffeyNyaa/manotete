#include "manotete/game/ui/recording_wall_clock.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MANO_RECORDING_WALL_CLOCK_LIMIT 1024U

typedef struct mano_wall_clock_entry {
    int64_t epoch_ms;
    char *text;
} mano_wall_clock_entry_t;

struct mano_recording_wall_clock {
    mano_wall_clock_entry_t *entries;
    size_t count;
    size_t capacity;
};

static void mano_wall_clock_format(int64_t epoch_ms, char *out,
                                   size_t capacity) {
    const time_t seconds = (time_t)(epoch_ms / 1000);
    struct tm broken;
    memset(&broken, 0, sizeof(broken));

#ifdef _WIN32
    if (localtime_s(&broken, &seconds) != 0) {
        (void)gmtime_s(&broken, &seconds);
    }
#else
    if (localtime_r(&seconds, &broken) == NULL) {
        (void)gmtime_r(&seconds, &broken);
    }
#endif

    snprintf(out, capacity, "%04d-%02d-%02d %02d:%02d", broken.tm_year + 1900,
             broken.tm_mon + 1, broken.tm_mday, broken.tm_hour, broken.tm_min);
}

mano_recording_wall_clock_t *mano_recording_wall_clock_create(void) {
    return calloc(1, sizeof(mano_recording_wall_clock_t));
}

void mano_recording_wall_clock_destroy(mano_recording_wall_clock_t *clock) {
    if (clock == NULL) {
        return;
    }

    for (size_t i = 0; i < clock->count; ++i) {
        free(clock->entries[i].text);
    }

    free(clock->entries);
    free(clock);
}

mano_recording_wall_clock_t *mano_recording_wall_clock_instance(void) {
    static mano_recording_wall_clock_t *clock = NULL;

    if (clock == NULL) {
        clock = mano_recording_wall_clock_create();
    }

    return clock;
}

const char *mano_recording_wall_clock_text(mano_recording_wall_clock_t *clock,
                                           int64_t epoch_ms) {
    if (clock == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < clock->count; ++i) {
        if (clock->entries[i].epoch_ms == epoch_ms) {
            return clock->entries[i].text;
        }
    }

    char stamp[32];
    mano_wall_clock_format(epoch_ms, stamp, sizeof(stamp));

    if (clock->count >= MANO_RECORDING_WALL_CLOCK_LIMIT) {
        for (size_t i = 0; i < clock->count; ++i) {
            free(clock->entries[i].text);
        }

        clock->count = 0;
    }

    if (clock->count == clock->capacity) {
        const size_t next = clock->capacity > 0 ? clock->capacity * 2U : 64U;

        mano_wall_clock_entry_t *grown =
            realloc(clock->entries, next * sizeof(*grown));

        if (grown == NULL) {
            return NULL;
        }

        clock->entries = grown;
        clock->capacity = next;
    }

    const size_t size = strlen(stamp) + 1U;
    char *copy = malloc(size);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, stamp, size);
    mano_wall_clock_entry_t *entry = &clock->entries[clock->count++];
    entry->epoch_ms = epoch_ms;
    entry->text = copy;
    return copy;
}
