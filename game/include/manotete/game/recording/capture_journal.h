#ifndef MANO_GAME_RECORDING_CAPTURE_JOURNAL_H
#define MANO_GAME_RECORDING_CAPTURE_JOURNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/recording/definition_types.h"
#include "manotete/game/recording/event_types.h"
#include "manotete/game/recording/manifest_types.h"

/// A completed voice clip whose journal line is stamped by the recorder.
typedef struct mano_encoded_voice {
    /// Completion time that keeps the journal monotonic; the clip keeps its own
    /// first-chunk time in the event.
    uint64_t time_ms;

    mano_recording_voice_event_t voice;
} mano_encoded_voice_t;

/// One unit of background work queued through the capture journal's pool.
typedef struct mano_capture_work {
    void (*run)(void *context);
    void (*discard)(void *context);
    void *context;
} mano_capture_work_t;

/// Everything the journal needs from the recorder that owns it. The journal
/// takes ownership of `directory`, `events_path` and `meta` on success.
typedef struct mano_journal_setup {
    char *directory;
    char *events_path;
    mano_manifest_t meta;
    uint64_t start_ticks;
    int worker_count;

    void (*report_failure)(void *context, const char *reason,
                           size_t reason_size);

    bool (*failed)(void *context);
    void *context;
} mano_journal_setup_t;

/// Buffers captured events, flushes them from workers, and writes the journal
/// tail, the final manifest and the done marker. All file I/O happens on the
/// workers; the recorder only feeds it.
typedef struct mano_capture_journal mano_capture_journal_t;

/// Creates a journal and its worker pool, taking ownership of the setup's
/// paths and manifest; NULL on allocation failure.
mano_capture_journal_t *
mano_capture_journal_create(mano_journal_setup_t *setup);

/// Releases the journal and joins its workers; NULL is a no-op.
void mano_capture_journal_destroy(mano_capture_journal_t *journal);

/// Queues background work; false when the pool cannot queue it. `discard` runs
/// once the job is collected or dropped, matching `mano_task_pool_submit`.
bool mano_capture_journal_submit(mano_capture_journal_t *journal,
                                 mano_capture_work_t work);

/// Queues one character definition; the lines keep capture order.
/// @return True when the definition was queued, false on allocation failure.
bool mano_capture_journal_append_character(
    mano_capture_journal_t *journal,
    const mano_recording_character_definition_t *value);

/// Buffers a captured event, timestamped monotonically by the journal.
void mano_capture_journal_push(mano_capture_journal_t *journal,
                               const mano_recording_event_t *value);

/// Buffers an event from before capture began: it keeps time zero and does not
/// start the playable duration of an otherwise silent session.
void mano_capture_journal_push_seed(mano_capture_journal_t *journal,
                                    const mano_recording_event_t *value);

/// Buffers a completed voice event for the main thread to collect.
void mano_capture_journal_push_voice(mano_capture_journal_t *journal,
                                     const mano_encoded_voice_t *value);

/// Collects worker results and flushes buffered events when due.
void mano_capture_journal_update(mano_capture_journal_t *journal,
                                 uint64_t now_ticks);

/// Saves the journal tail, the final manifest and the done marker once every
/// queued job finished. `fallback_duration_ms` is what the manifest carries
/// when the journal recorded nothing to measure against.
void mano_capture_journal_finish(mano_capture_journal_t *journal,
                                 int64_t end_ms, uint64_t fallback_duration_ms);

/// True once the directory is complete and has its done marker.
bool mano_capture_journal_finished(const mano_capture_journal_t *journal);

/// Waits up to `timeout_ms` for the save; false when it is still running.
bool mano_capture_journal_wait_finished(mano_capture_journal_t *journal,
                                        uint32_t timeout_ms);

#endif // MANO_GAME_RECORDING_CAPTURE_JOURNAL_H
