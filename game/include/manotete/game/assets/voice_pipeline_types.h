#ifndef MANOTETE_GAME_ASSETS_VOICE_PIPELINE_TYPES_H
#define MANOTETE_GAME_ASSETS_VOICE_PIPELINE_TYPES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice.h"

namespace manotete::game::assets::voice_detail {
inline constexpr std::size_t request_capacity = 8;
inline constexpr std::size_t status_capacity = request_capacity * 3;

/// One utterance waiting for the worker, with the glossary its translation
/// receives.
struct voice_request {
    std::uint32_t speaker = 0;
    std::int32_t scene = 0;
    std::uint32_t utterance = 0;
    std::string text;
    std::string speaker_path;
    std::string reference_id;
    std::string language;
    std::string target_language;
    std::vector<engine::inference::term> terms;

    /// The expressive delivery the speaker asked for; only an online model
    /// that accepts a tone prompt reads it.
    data::tts_tone tone = data::tts_tone::Default;
};
} // namespace manotete::game::assets::voice_detail

#endif // MANOTETE_GAME_ASSETS_VOICE_PIPELINE_TYPES_H
