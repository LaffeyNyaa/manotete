#ifndef MANOTETE_GAME_DATA_MODEL_JSON_H
#define MANOTETE_GAME_DATA_MODEL_JSON_H

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"

namespace manotete::game::data {
/// The JSON shape a stored character, map scene or music track keeps across
/// character.json, map.json, script packages and recording definitions.
class model_json {
  public:
    using json = nlohmann::ordered_json;

    /// The colour array character.json stores for a character.
    static json color_to_json(const std::array<std::uint8_t, 3> &color);

    /// One map scene entry in the shape map.json and a recording's map
    /// definition both store it.
    static json scene_to_json(const scene &value);

    /// Reads one stored scene entry strictly; a field of the wrong type fails.
    /// @param value The JSON entry to read.
    /// @param out Receives the scene on success.
    /// @return Whether the entry was well formed.
    /// @throws nlohmann::json::exception When an array access is out of range.
    static bool scene_from_json(const json &value, scene &out);

    /// One music track entry in the shape map.json and a recording's map
    /// definition both store it.
    static json music_to_json(const music_track &value);

    /// Reads one stored music track strictly; a field of the wrong type fails.
    /// @param value The JSON entry to read.
    /// @param out Receives the music track on success.
    /// @return Whether the entry was well formed.
    /// @throws nlohmann::json::exception When an array access is out of range.
    static bool music_from_json(const json &value, music_track &out);

    /// One expression entry's fields, whichever character type owns them.
    struct expression_entry {
        std::string_view name;
        std::string_view sprite;
        bool non_humanoid = false;
    };

    /// Writes one expression entry under the names character.json gives its
    /// fields.
    static json expression_to_json(const expression_entry &value);

    /// Reads one stored expression entry strictly; a missing `non_humanoid`
    /// keeps the character's own framing.
    /// @param value The JSON entry to read.
    /// @param default_non_humanoid Framing to assume when the field is absent.
    /// @param out Receives the expression on success.
    /// @return Whether the entry was well formed.
    /// @throws std::exception When JSON access or allocation fails.
    static bool expression_from_json(const json &value,
                                     bool default_non_humanoid,
                                     expression &out);

    /// Writes a character as character.json stores it.
    static json character_to_json(const character &value);

    /// Reads the id, name, colour, framing and expressions of a character
    /// entry, ignoring the other fields character.json carries, so a recording
    /// can read the subset it stores.
    /// @param root The JSON entry to read.
    /// @param out Receives the character on success.
    /// @return Whether the entry was well formed.
    /// @throws std::exception When JSON access or allocation fails.
    static bool character_record_from_json(const json &root, character &out);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MODEL_JSON_H
