#ifndef MANO_GAME_ASSETS_VOICE_TYPES_H
#define MANO_GAME_ASSETS_VOICE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/tone.h"

typedef enum mano_asset_voice_state {
    MANO_ASSET_VOICE_STATE_LOADING = 0,
    MANO_ASSET_VOICE_STATE_READY,
    MANO_ASSET_VOICE_STATE_FAILED,
} mano_asset_voice_state_t;

/// Which model the loader thread is bringing up; Speech while it runs no local
/// load, because only translation still has one.
typedef enum mano_asset_voice_phase {
    MANO_ASSET_VOICE_PHASE_SPEECH = 0,
    MANO_ASSET_VOICE_PHASE_TRANSLATION,
} mano_asset_voice_phase_t;

/// The stage an utterance has reached on the worker thread.
typedef enum mano_asset_voice_status {
    MANO_ASSET_VOICE_STATUS_CLEAR = 0,
    MANO_ASSET_VOICE_STATUS_TRANSLATING,
    MANO_ASSET_VOICE_STATUS_SYNTHESIZING,
} mano_asset_voice_status_t;

/// One streamed piece of an utterance; the closing piece carries no samples.
/// `samples` is a borrowed run of `frame_count` int16 values owned by the
/// chunk queue entry until `mano_asset_voice_chunk_destroy`.
typedef struct mano_asset_voice_chunk {
    uint32_t speaker;
    int32_t scene;
    uint32_t utterance;
    uint32_t sample_rate;
    uint32_t frame_count;
    bool last;
    int16_t *samples;
} mano_asset_voice_chunk_t;

/// A stage change of one utterance, reported as the worker reaches it.
typedef struct mano_asset_voice_status_event {
    uint32_t speaker;
    int32_t scene;
    mano_asset_voice_status_t status;
} mano_asset_voice_status_event_t;

/// Provider credentials and model choices for online speech and translation.
/// Every text is an owned NUL-terminated block; NULL means empty.
typedef struct mano_asset_voice_online_config {
    char *tts_provider;
    char *tts_key;
    char *tts_model;
    char *mt_provider;
    char *mt_key;
    char *mt_model;
} mano_asset_voice_online_config_t;

/// Which online services this runtime may use.
typedef struct mano_asset_voice_backend {
    bool tts_online;
    bool mt_online;
    mano_asset_voice_online_config_t online;
} mano_asset_voice_backend_t;

/// One translation glossary term owned by a queued request.
typedef struct mano_asset_voice_term {
    char *source;
    char *target;
} mano_asset_voice_term_t;

/// One utterance handed to the pipeline. Every text is borrowed for the call.
typedef struct mano_asset_voice_submission {
    uint32_t speaker;
    int32_t scene;
    const char *text;
    size_t text_size;
    const char *speaker_path;
    size_t speaker_path_size;
    const char *language;
    size_t language_size;
    const char *target_language;
    size_t target_language_size;
    const char *reference_id;
    size_t reference_size;
    const mano_story_term_t *terms;
    size_t term_count;
    mano_tts_tone_t tone;

    /// Id the caller already reserved for this line; zero lets the queue
    /// assign one.
    uint32_t utterance;
} mano_asset_voice_submission_t;

#endif // MANO_GAME_ASSETS_VOICE_TYPES_H
