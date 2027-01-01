#ifndef MANO_GAME_ASSETS_VOICE_PIPELINE_TYPES_H
#define MANO_GAME_ASSETS_VOICE_PIPELINE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/assets/voice_types.h"

#define MANO_ASSET_VOICE_REQUEST_CAPACITY 8U
#define MANO_ASSET_VOICE_STATUS_CAPACITY                                       \
    (MANO_ASSET_VOICE_REQUEST_CAPACITY * 3U)

/// One utterance waiting for the worker, with owned copies of its texts and
/// the glossary its translation receives.
typedef struct mano_asset_voice_request {
    uint32_t speaker;
    int32_t scene;
    uint32_t utterance;
    char *text;
    char *speaker_path;
    char *reference_id;
    char *language;
    char *target_language;
    mano_asset_voice_term_t *terms;
    size_t term_count;
    mano_tts_tone_t tone;
} mano_asset_voice_request_t;

/// Initializes an empty request.
void mano_asset_voice_request_init(mano_asset_voice_request_t *request);

/// Releases every string and term owned by `request` and zeroes it.
void mano_asset_voice_request_destroy(mano_asset_voice_request_t *request);

/// Copies `submission` into an owned request.
/// @return OK on success, an error on allocation failure.
mano_status_t mano_asset_voice_request_from_submission(
    mano_asset_voice_request_t *request,
    const mano_asset_voice_submission_t *submission);

#endif // MANO_GAME_ASSETS_VOICE_PIPELINE_TYPES_H
