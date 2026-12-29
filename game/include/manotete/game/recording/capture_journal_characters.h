#ifndef MANO_GAME_RECORDING_CAPTURE_JOURNAL_CHARACTERS_H
#define MANO_GAME_RECORDING_CAPTURE_JOURNAL_CHARACTERS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/definition_types.h"

/// Queues encoded character definitions and writes them in capture order from
/// a worker thread, retrying a failed batch up to three times.
typedef struct mano_capture_character_writer mano_capture_character_writer_t;

/// Creates a writer for `directory`, taking ownership of `directory`.
/// @return New handle, or NULL on allocation failure.
mano_capture_character_writer_t *mano_capture_character_writer_create(
    char *directory,
    void (*report_failure)(void *context, const char *reason,
                           size_t reason_size),
    void *context);

/// Releases the writer and any queued lines; NULL is a no-op.
void mano_capture_character_writer_destroy(
    mano_capture_character_writer_t *writer);

/// Encodes and queues `value`; when no writer job is in flight, `run` is
/// invoked with `run_context` so the caller can submit
/// `mano_capture_character_writer_run` to its worker pool.
/// @return True when the definition was queued, false on allocation failure.
bool mano_capture_character_writer_append(
    mano_capture_character_writer_t *writer,
    const mano_recording_character_definition_t *value,
    bool (*submit)(void *context, void (*run)(void *), void *run_context),
    void *submit_context);

/// Writing callback passed to `submit`; drains queued definitions.
void mano_capture_character_writer_run(void *context);

#endif // MANO_GAME_RECORDING_CAPTURE_JOURNAL_CHARACTERS_H
