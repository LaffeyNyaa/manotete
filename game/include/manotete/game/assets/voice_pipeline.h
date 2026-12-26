#ifndef MANOTETE_GAME_ASSETS_VOICE_PIPELINE_H
#define MANOTETE_GAME_ASSETS_VOICE_PIPELINE_H

#include <string>

#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/assets/voice_pipeline_types.h"
#include "manotete/game/assets/voice_runtime.h"

namespace manotete::game::assets::voice_detail {
/// Serializes online voice requests and their status updates for one runtime.
class voice_pipeline {
  public:
    /// Reports one stage change of `request` to the public API.
    static void emit_status(voice_runtime &runtime,
                            const voice_request &request, voice_status status);

    /// Counts one sample that never became usable and logs why, so a failure
    /// the pipeline only works around still reaches the console and loading
    /// screen.
    static void record_failure(voice_runtime &runtime, const std::string &path,
                               const std::string &reason);

    /// The cloned online voice id of `path`, enrolling the sample on first use.
    static std::string ensure_cloned(voice_runtime &runtime,
                                     const std::string &path);

    /// Runs one request through translation and synthesis, always ending with
    /// the closing chunk so a failed stage cannot strand the utterance.
    static void run_request(voice_runtime &runtime,
                            engine::inference::bridge *model,
                            const voice_request &request);
};
} // namespace manotete::game::assets::voice_detail

#endif // MANOTETE_GAME_ASSETS_VOICE_PIPELINE_H
