#ifndef MANO_GAME_DATA_SCENE_ENTRY_PARSER_H
#define MANO_GAME_DATA_SCENE_ENTRY_PARSER_H

#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/model_types.h"

/// One stored adjacency edge waiting until every scene exists.
typedef struct mano_scene_adjacency_edge {
    size_t scene_index;
    int other_index;
} mano_scene_adjacency_edge_t;

/// Collected adjacency edges, a plain `{ items, count, capacity }` struct.
typedef struct mano_scene_adjacency_edge_list {
    mano_scene_adjacency_edge_t *items;
    size_t count;
    size_t capacity;
} mano_scene_adjacency_edge_list_t;

/// Parses one scene entry of a map.json document: it appends the scene and
/// collects that scene's adjacency edges, which apply once every scene exists.
/// @param item JSON entry to read; must not be NULL.
/// @param map_data Map the scene is added to, modified in place.
/// @param edges Collected adjacency edges, appended to; must not be NULL.
void mano_scene_entry_parser_parse(const mano_json_t *item,
                                   const mano_map_t *map_data,
                                   mano_scene_adjacency_edge_list_t *edges);

#endif // MANO_GAME_DATA_SCENE_ENTRY_PARSER_H
