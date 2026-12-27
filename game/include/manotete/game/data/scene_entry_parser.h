#ifndef MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H
#define MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H

#include <cstddef>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/data/map.h"

namespace manotete::game::data {
/// Parses one scene entry of a map.json document: it appends the scene and
/// collects that scene's adjacency edges, which apply once every scene exists.
class scene_entry_parser {
  public:
    /// One stored adjacency edge. It waits because a scene may name an
    /// adjacency to a scene that has not been parsed yet; the pairs apply once
    /// every scene exists.
    struct adjacency_edge {
        std::size_t scene_index;
        int other_index;
    };

    /// @param item JSON entry to read.
    /// @param map_data Map the scene is added to, modified in place.
    /// @param edges Collected adjacency edges, appended to.
    /// @throws nlohmann::json::exception, std::bad_alloc on access or
    /// allocation failure.
    static void parse(const nlohmann::ordered_json &item, map &map_data,
                      std::vector<adjacency_edge> &edges);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_SCENE_ENTRY_PARSER_H
