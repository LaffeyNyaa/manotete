#ifndef MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H
#define MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H

#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/data/map.h"
#include "manotete/game/data/storage_internal_types.h"

namespace manotete::game::data::detail {
/// Parses one scene entry of a map.json document: it appends the scene and
/// collects that scene's adjacency edges, which apply once every scene exists.
class scene_entry_parser {
  public:
    /// @param item JSON entry to read.
    /// @param map_data Map the scene is added to, modified in place.
    /// @param edges Collected adjacency edges, appended to.
    /// @throws nlohmann::json::exception, std::bad_alloc on access or
    /// allocation failure.
    static void parse(const nlohmann::ordered_json &item, map &map_data,
                      std::vector<adjacency_edge> &edges);
};
} // namespace manotete::game::data::detail

#endif // MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H
