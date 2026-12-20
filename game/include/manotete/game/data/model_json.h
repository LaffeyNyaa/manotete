#ifndef MANOTETE_GAME_DATA_MODEL_JSON_H
#define MANOTETE_GAME_DATA_MODEL_JSON_H

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"

/// The JSON shape a stored character, map scene or music track keeps across
/// character.json, map.json, script packages and recording definitions.
namespace manotete::game::data::model_json {
using json = nlohmann::ordered_json;

/// The colour array character.json stores for a character.
json color_to_json(const std::array<std::uint8_t, 3> &color);

/// One map scene entry in the shape map.json and a recording's map definition
/// both store it.
json scene_to_json(const scene &value);

/// Reads one stored scene entry strictly; a field of the wrong type fails.
bool scene_from_json(const json &value, scene &out);

/// One music track entry in the shape map.json and a recording's map
/// definition both store it.
json music_to_json(const music_track &value);

/// Reads one stored music track strictly; a field of the wrong type fails.
bool music_from_json(const json &value, music_track &out);

/// One expression entry's fields, whichever character type owns them.
struct expression_entry {
    std::string_view name;
    std::string_view sprite;
    bool non_humanoid = false;
};

/// Writes one expression entry under the names character.json gives its
/// fields.
json expression_to_json(const expression_entry &value);

/// Reads one stored expression entry strictly; a missing `non_humanoid` keeps
/// the character's own framing.
bool expression_from_json(const json &value, bool default_non_humanoid,
                          expression &out);

/// Writes a character as character.json stores it.
json character_to_json(const character &value);

/// Reads the id, name, colour, framing and expressions of a character entry,
/// ignoring the other fields character.json carries, so a recording can read
/// the subset it stores.
bool character_record_from_json(const json &root, character &out);
} // namespace manotete::game::data::model_json

#endif // MANOTETE_GAME_DATA_MODEL_JSON_H
