#ifndef MANO_GAME_DATA_SCRIPT_JSON_H
#define MANO_GAME_DATA_SCRIPT_JSON_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/script_types.h"

/// Reads the scalar fields of one stored line; missing or mistyped fields keep
/// their defaults, and a tone outside the enum is ignored.
/// @param line_item JSON line entry to read; may be NULL.
/// @param out Receives the line on success, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_script_json_line_from_json(const mano_json_t *line_item,
                                              mano_script_line_t *out);

/// Reads up to `MANO_SCRIPT_ACTOR_LIMIT` actors, so a package cannot grow a
/// cast the stage cannot draw.
/// @param line_item JSON line entry to read; may be NULL.
/// @param out Receives the actors, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_script_json_actors_from_json(const mano_json_t *line_item,
                                                mano_script_actor_list_t *out);

/// The bound map scene of a scene entry; a negative stored value means no
/// scene, matching the package JSON's `-1` contract.
/// @param scene_item JSON scene entry to read; may be NULL.
/// @param has_map_scene Receives whether the entry is bound.
/// @param out Receives the scene index when bound.
/// @return True when `scene_item` carries a non-negative integer.
bool mano_script_json_map_scene_from_json(const mano_json_t *scene_item,
                                          bool *has_map_scene, int *out);

/// The indoor echo snapshot of a scene entry; false when the field is absent
/// or mistyped, so a legacy document can fall back to its bound scene.
/// @param scene_item JSON scene entry to read; may be NULL.
/// @param out Receives the stored boolean.
/// @return True when `scene_item` carries `indoor_echo` as a boolean.
bool mano_script_json_indoor_echo_from_json(const mano_json_t *scene_item,
                                            bool *out);

/// Serializes the scalar fields of one line in the stored key order.
/// @param line Line to write; must not be NULL.
/// @return The owned JSON object, or NULL on allocation failure.
mano_json_t *mano_script_json_line_to_json(const mano_script_line_t *line);

/// Serializes the actor list of one line.
/// @param line Line to write; must not be NULL.
/// @return The owned JSON array, or NULL on allocation failure.
mano_json_t *
mano_script_json_line_actors_to_json(const mano_script_line_t *line);

#endif // MANO_GAME_DATA_SCRIPT_JSON_H
