#ifndef MANOTETE_GAME_NET_CHARACTER_JSON_H
#define MANOTETE_GAME_NET_CHARACTER_JSON_H

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"

namespace manotete::game::net {
/// One expression a character.json lists, still relative to the character's
/// own directory. An absent flag means the document predates the per-expression
/// framing, so the caller falls back to the character-level one.
struct character_expression_json {
    std::string name;
    std::string sprite;
    std::optional<bool> non_humanoid;
};

/// A color field with one present flag per channel, because a JSON array may
/// name only some channels and the rest must keep the caller's default.
struct character_color_json {
    std::array<std::uint8_t, 3> value{};
    std::array<bool, 3> present{};
};

struct character_preset_json {
    std::string text;
    std::optional<std::string> name;
    std::optional<std::string> voice;
};

/// The parts of a character.json the client's runtime load and a bot's sync
/// share; an absent optional leaves the caller's own default in place.
struct character_json {
    std::optional<std::string> name;
    std::optional<character_color_json> color;
    std::optional<data::gender_kind> gender;
    std::optional<bool> humanoid;
    std::optional<data::tts_language> speech_language;
    std::optional<std::string> fish_audio_voice;
    std::optional<std::string> voice;
    std::optional<std::string> persona;
    std::vector<character_expression_json> expressions;
    std::vector<character_preset_json> presets;
    std::vector<data::term> terms;
};

/// Parses one character.json; nullopt only when the text is not a JSON object,
/// so one mistyped field never discards the rest of the character.
/// @throws std::bad_alloc or nlohmann::json::exception on JSON parsing.
std::optional<character_json> parse_character_json(std::string_view text);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_CHARACTER_JSON_H
