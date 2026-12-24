#ifndef MANOTETE_GAME_DATA_CHARACTER_H
#define MANOTETE_GAME_DATA_CHARACTER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/game/data/model_common.h"

namespace manotete::game::data {
struct character {
    std::string id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    gender_kind gender = gender_kind::Female;

    /// Legacy character-level framing, kept only until the stages switch to the
    /// per-expression flag; `expression::non_humanoid` is authoritative.
    bool humanoid = true;

    tts_language speech_language = tts_language::Original;
    std::string voice;
    std::string fish_audio_voice;

    /// The persona text an online model reads when it plays this character.
    std::string persona;

    std::vector<expression> expressions;
    std::vector<term> terms;
    std::vector<preset> presets;

    expression &expression_add(const std::string &name,
                               const std::string &sprite);

    void expression_remove(std::size_t index);
    void expression_move(std::size_t from, std::size_t to);

    /// Adds an empty translation term; null when the limit is reached.
    term *term_add();

    void term_remove(std::size_t index);

    /// Adds an empty preset; null when the limit is reached.
    preset *preset_add();

    void preset_remove(std::size_t index);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_CHARACTER_H
