#ifndef MANOTETE_GAME_DATA_SCRIPT_JSON_H
#define MANOTETE_GAME_DATA_SCRIPT_JSON_H

#include <optional>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/data/script.h"

namespace manotete::game::data::script_json {
using json = nlohmann::ordered_json;

/// Reads the scalar fields of one stored line; missing or mistyped fields keep
/// their defaults, and a tone outside the enum is ignored.
script_line line_from_json(const json &line_item);

/// Reads up to `script_actor_limit` actors, so a package cannot grow a cast the
/// stage cannot draw.
std::vector<script_actor> actors_from_json(const json &line_item);

/// The bound map scene of a scene entry; a negative stored value means no
/// scene, matching the package JSON's `-1` contract.
std::optional<int> map_scene_from_json(const json &scene_item);

/// The indoor echo snapshot of a scene entry; empty when the field is absent
/// or mistyped, so a legacy document can fall back to its bound scene.
std::optional<bool> indoor_echo_from_json(const json &scene_item);

/// Serializes the scalar fields of one line in the stored key order.
json line_to_json(const script_line &line);

json line_actors_to_json(const script_line &line);
} // namespace manotete::game::data::script_json

#endif // MANOTETE_GAME_DATA_SCRIPT_JSON_H
