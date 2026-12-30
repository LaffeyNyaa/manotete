#ifndef MANO_GAME_RECORDING_CAPTURE_JOURNAL_TYPES_H
#define MANO_GAME_RECORDING_CAPTURE_JOURNAL_TYPES_H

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

#endif // MANO_GAME_RECORDING_CAPTURE_JOURNAL_TYPES_H
