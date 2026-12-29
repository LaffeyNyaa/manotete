#ifndef MANO_GAME_ASSETS_VOICE_STAGES_H
#define MANO_GAME_ASSETS_VOICE_STAGES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/media/audio_normalize_types.h"
#include "manotete/game/assets/voice_pipeline_types.h"
#include "manotete/game/assets/voice_runtime.h"

/// Records `path` as settled so the public API stops asking about it.
void mano_asset_voice_stages_mark_settled(mano_asset_voice_runtime_t *runtime,
                                          const char *path, size_t path_size);

/// Appends one synthesized chunk to the runtime, normalized on arrival.
/// Takes ownership of `samples`, which the caller must leave allocated.
/// @param frame_count Number of int16 samples in `samples`.
void mano_asset_voice_stages_push_chunk(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_request_t *request,
    mano_voice_loudness_lock_t *loudness, uint32_t sample_rate,
    int16_t *samples, size_t frame_count, bool last);

/// Translates the request's text, online or with the local model.
/// @param speech Receives the translated text, allocated by the callee and
/// released by the caller with `free`; untouched on failure.
/// @return True when a translation arrived.
bool mano_asset_voice_stages_translate(
    mano_asset_voice_runtime_t *runtime, mano_bridge_t *model,
    const mano_asset_voice_request_t *request, char **speech);

/// Synthesizes `speech` and reports the rate the audio arrived at.
/// @return Sample rate of the delivered audio, or zero when none came.
uint32_t
mano_asset_voice_stages_synthesize(mano_asset_voice_runtime_t *runtime,
                                   const mano_asset_voice_request_t *request,
                                   mano_voice_loudness_lock_t *loudness,
                                   const char *speech, const char *voice_id);

#endif // MANO_GAME_ASSETS_VOICE_STAGES_H
