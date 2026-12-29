#ifndef MANO_GAME_ASSETS_VOICE_PIPELINE_H
#define MANO_GAME_ASSETS_VOICE_PIPELINE_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice_pipeline_types.h"
#include "manotete/game/assets/voice_runtime.h"
#include "manotete/game/assets/voice_types.h"

/// Reports one stage change of `request` to the public API.
void mano_asset_voice_pipeline_emit_status(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_request_t *request,
    mano_asset_voice_status_t status);

/// Counts one sample that never became usable and logs why.
void mano_asset_voice_pipeline_record_failure(
    mano_asset_voice_runtime_t *runtime, const char *path, size_t path_size,
    const char *reason);

/// The cloned online voice id of `path`, enrolling the sample on first use.
/// @return OK and the voice id, which the caller frees; empty text on refusal.
mano_text_result_t
mano_asset_voice_pipeline_ensure_cloned(mano_asset_voice_runtime_t *runtime,
                                        const char *path);

/// Runs one request through translation and synthesis, always ending with the
/// closing chunk so a failed stage cannot strand the utterance.
void mano_asset_voice_pipeline_run_request(
    mano_asset_voice_runtime_t *runtime, mano_bridge_t *model,
    const mano_asset_voice_request_t *request);

#endif // MANO_GAME_ASSETS_VOICE_PIPELINE_H
