#include "manotete/engine/video/temp_name.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <SDL3/SDL_timer.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

// The stamp and the counter both fit a fixed buffer: a 64-bit second count, a
// 9-digit nanosecond remainder and a 32-bit counter stay far below this size,
// so a truncated name can never come out of the formatting step.
enum { TEMP_NAME_BUFFER_SIZE = 96 };

// SDL counts nanoseconds in a 64-bit word, and the name keeps the second and
// nanosecond halves apart for readability.
static const uint64_t TEMP_NAME_NANOS_PER_SECOND = 1000000000U;

struct mano_temp_name {
    atomic_uint next;
};

mano_temp_name_t *mano_temp_name_create(void) {
    mano_temp_name_t *counter = malloc(sizeof(mano_temp_name_t));

    if (counter == NULL) {
        return NULL;
    }

    atomic_init(&counter->next, 0U);
    return counter;
}

void mano_temp_name_destroy(mano_temp_name_t *counter) { free(counter); }

// The process-wide counter lives behind one gate, so two exports can never
// claim the same name even when they start in the same clock tick. This is the
// C equivalent of the original `instance()` singleton: the process owns it for
// its whole life.
typedef struct {
    once_flag once;
    mano_temp_name_t *value;
} mano_temp_name_slot_t;

static mano_temp_name_slot_t *temp_name_slot(void) {
    static mano_temp_name_slot_t slot = {ONCE_FLAG_INIT, NULL};
    return &slot;
}

static void init_instance(void) {
    temp_name_slot()->value = mano_temp_name_create();
}

mano_temp_name_t *mano_temp_name_instance(void) {
    mano_temp_name_slot_t *slot = temp_name_slot();
    call_once(&slot->once, init_instance);
    return slot->value;
}

// The name keeps the second and nanosecond halves of SDL's tick reading apart
// so a path stays readable while sorting by time.
static mano_status_t format_name(uint64_t ticks, unsigned serial, char *out,
                                 size_t out_size) {
    const int written = snprintf(
        out, out_size, "video-%llu-%09llu-%u.mp4",
        (unsigned long long)(ticks / TEMP_NAME_NANOS_PER_SECOND),
        (unsigned long long)(ticks % TEMP_NAME_NANOS_PER_SECOND), serial);

    return written > 0 && (size_t)written < out_size ? MANO_OK : MANO_ERR_RANGE;
}

// Joins the generated name onto the directory, reporting a failed join as the
// allocation failure it is: the platform join only allocates.
static mano_text_result_t join_name(const char *directory, const char *name) {
    const mano_text_result_t joined =
        mano_file_join(directory, strlen(directory), name, strlen(name));

    if (joined.status == MANO_OK && joined.text != NULL) {
        return joined;
    }

    const mano_status_t failure =
        joined.status == MANO_OK ? MANO_ERR_ALLOC : joined.status;

    return (mano_text_result_t){failure, NULL};
}

mano_text_result_t mano_temp_name_make(mano_temp_name_t *counter) {
    const mano_text_result_t directory = mano_paths_pref_directory();

    // An unavailable preferences directory leaves no place to stage the file,
    // which the caller reports as a failed export rather than a bad path.
    if (directory.status != MANO_OK || directory.text == NULL ||
        directory.text[0] == '\0') {
        const mano_status_t failure =
            directory.status == MANO_ERR_ALLOC ? MANO_ERR_ALLOC : MANO_ERR_IO;

        free(directory.text);
        return (mano_text_result_t){failure, NULL};
    }

    const unsigned serial =
        counter != NULL ? atomic_fetch_add(&counter->next, 1U) : 0U;

    // SDL's tick counter is the monotonic reading every platform this engine
    // ships on provides, and it needs no header the game's minimum API levels
    // cannot offer; the original stamp was `steady_clock`.
    const uint64_t ticks = SDL_GetTicksNS();

    char name[TEMP_NAME_BUFFER_SIZE];

    mano_text_result_t result = {MANO_ERR_ALLOC, NULL};

    if (format_name(ticks, serial, name, sizeof(name)) == MANO_OK) {
        result = join_name(directory.text, name);
    }

    free(directory.text);
    return result;
}
