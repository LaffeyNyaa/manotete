#ifndef MANOTETE_GAME_DATA_STORAGE_JSON_H
#define MANOTETE_GAME_DATA_STORAGE_JSON_H

#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"

namespace manotete::game::data::storage_detail {
using json = nlohmann::ordered_json;

/// Parses `file_name` inside `directory`; empty when the file is missing or
/// unreadable, so one damaged entity never stops the whole load.
std::optional<json> read_document(const std::string &directory,
                                  std::string_view file_name);

/// Parses a full character document the way character.json stores it, taking
/// `id` as the folder id the paths self-heal towards; false when the root is
/// not an object.
bool character_from_json(const json &root, std::string_view id, character &out);

/// Parses a full map document the way map.json stores it; false when the root
/// is not an object.
bool map_from_json(const json &root, std::string_view id, map &out);

/// Writes a map as map.json stores it, the shape the library, the script
/// snapshot and the package manifests all share.
json map_document_to_json(const map &map_data);
} // namespace manotete::game::data::storage_detail

#endif // MANOTETE_GAME_DATA_STORAGE_JSON_H
