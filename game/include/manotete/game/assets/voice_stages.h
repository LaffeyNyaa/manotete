#ifndef MANOTETE_GAME_ASSETS_VOICE_STAGES_H
#define MANOTETE_GAME_ASSETS_VOICE_STAGES_H

#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/voice_pipeline.h"

namespace manotete::game::assets::voice_detail {
/// The stages one utterance passes through, each reporting into the runtime
/// the voice class owns.
class voice_stages {
  public:
    /// Records `path` as settled so the public API stops asking about it.
    /// @param runtime Runtime whose settled list grows.
    /// @param path Sample path that reached its clone.
    static void mark_settled(voice_runtime &runtime, const std::string &path);

    /// Appends one synthesized chunk to the runtime, normalized on arrival.
    /// @param runtime Runtime receiving the chunk.
    /// @param request Utterance the chunk belongs to.
    /// @param loudness Gain lock of the utterance, shared by all its chunks.
    /// @param sample_rate Rate the chunk's samples are expressed at.
    /// @param samples Decoded PCM the chunk carries.
    /// @param last Whether this chunk closes the utterance.
    static void push_chunk(voice_runtime &runtime, const voice_request &request,
                           engine::media::voice_loudness_lock &loudness,
                           std::uint32_t sample_rate,
                           std::vector<std::int16_t> samples, bool last);

    /// Translates the request's text, online or with the local model.
    /// @param runtime Runtime the request runs on.
    /// @param model Local translation model, or nullptr when none is loaded.
    /// @param request Utterance to translate.
    /// @param speech Recipient for the translated text.
    /// @return True when a translation arrived and `speech` holds it.
    static bool translate_stage(voice_runtime &runtime,
                                engine::inference::bridge *model,
                                const voice_request &request,
                                std::string &speech);

    /// Synthesizes `speech` and reports the rate the audio arrived at.
    /// @param runtime Runtime the request runs on.
    /// @param request Utterance being spoken.
    /// @param loudness Gain lock of the utterance, shared by all its chunks.
    /// @param speech Text to speak.
    /// @param voice_id Cloned voice id that speaks it.
    /// @return The sample rate of the delivered audio, or zero when none came.
    static std::uint32_t
    synthesize_stage(voice_runtime &runtime, const voice_request &request,
                     engine::media::voice_loudness_lock &loudness,
                     const std::string &speech, const std::string &voice_id);
};
} // namespace manotete::game::assets::voice_detail

#endif // MANOTETE_GAME_ASSETS_VOICE_STAGES_H
