#ifndef MANO_GAME_DATA_MAP_H
#define MANO_GAME_DATA_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"

/// Builds an empty map with no spawn scene.
/// @param out Receives the map, replacing its contents.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_map_init(mano_map_t *out);

/// Releases every string and list `map_data` owns and clears it to the empty
/// state.
/// @param map_data Map to clear; NULL is a no-op.
void mano_map_destroy(mano_map_t *map_data);

/// Deep-copies `source`.
/// @param source Map to copy; must not be NULL.
/// @param out Receives the copy, replacing its contents.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC, which leaves
/// `out` empty.
mano_status_t mano_map_clone(const mano_map_t *source, mano_map_t *out);

/// Appends a scene at `placement`, copying its name.
/// @param map_data Map to extend; must not be NULL.
/// @param name Borrowed scene name.
/// @param name_size Byte count of `name`.
/// @param placement Where the scene stands.
/// @return The new scene's index, or -1 for a NULL `map_data` or an
/// allocation failure.
int mano_map_scene_add(mano_map_t *map_data, const char *name, size_t name_size,
                       mano_scene_placement_t placement);

/// Removes the scene at `index` and keeps adjacency lists, the spawn scene and
/// every scene index in step; out-of-range indices are ignored.
/// @param map_data Map to shrink; may be NULL.
/// @param index Scene position to drop.
void mano_map_scene_remove(mano_map_t *map_data, size_t index);

/// Links two scenes in both directions; ignored when either is out of range,
/// the indices are equal or the scenes are already linked.
/// @param map_data Map to extend; may be NULL.
/// @param scene_index First scene.
/// @param other_index Second scene.
void mano_map_scene_add_adjacent(mano_map_t *map_data, size_t scene_index,
                                 size_t other_index);

/// Unlinks two scenes in both directions; out-of-range ends are ignored.
/// @param map_data Map to shrink; may be NULL.
/// @param scene_index First scene.
/// @param other_index Second scene.
void mano_map_scene_remove_adjacent(mano_map_t *map_data, size_t scene_index,
                                    size_t other_index);

/// Moves one adjacency entry of `scene_index`; out-of-range values are ignored.
/// @param map_data Map to edit; may be NULL.
/// @param scene_index Scene whose list changes.
/// @param from Entry position to move.
/// @param to Entry position it lands on.
void mano_map_scene_move_adjacent(mano_map_t *map_data, size_t scene_index,
                                  size_t from, size_t to);

/// @param map_data Map to read; may be NULL.
/// @param scene_index Scene to inspect.
/// @param other_index Neighbouring scene index.
/// @return True when `scene_index` exists and its adjacency list names
/// `other_index`.
bool mano_map_scene_is_adjacent(const mano_map_t *map_data, size_t scene_index,
                                size_t other_index);

/// Collects the distinct storeys, snapped to whole storeys in ascending order.
/// @param map_data Map to inspect; must not be NULL.
/// @param out Receives the ascending floor list, replacing its contents; the
/// caller frees `out->items` with `free`.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC, which leaves
/// `out` empty.
mano_status_t mano_map_floors(const mano_map_t *map_data,
                              mano_floor_list_t *out);

/// Appends a copy of `track`.
/// @param map_data Map to extend; must not be NULL.
/// @param track Borrowed track to copy.
/// @return The new track's index, or -1 for a NULL argument or an allocation
/// failure.
int mano_map_music_add(mano_map_t *map_data, const mano_music_track_t *track);

/// Removes the track at `index`; out-of-range indices are ignored.
/// @param map_data Map to shrink; may be NULL.
/// @param index Track position to drop.
void mano_map_music_remove(mano_map_t *map_data, size_t index);

/// Looks up a track by its id.
/// @param map_data Map to inspect; may be NULL.
/// @param track_id Borrowed track id.
/// @param track_id_size Byte count of `track_id`.
/// @param out Receives the index of the first track with that id; may be NULL
/// when only the test matters.
/// @return True when a track matched.
bool mano_map_music_index(const mano_map_t *map_data, const char *track_id,
                          size_t track_id_size, size_t *out);

/// @param map_data Map to read; may be NULL.
/// @param index Scene position.
/// @return The scene at `index`, or NULL when `index` is out of range.
mano_scene_t *mano_map_scene_at(mano_map_t *map_data, size_t index);

/// @param map_data Map to read; may be NULL.
/// @param index Scene position.
/// @return The scene at `index`, or NULL when `index` is out of range.
const mano_scene_t *mano_map_scene_const_at(const mano_map_t *map_data,
                                            size_t index);

/// @param map_data Map to read; may be NULL.
/// @param index Track position.
/// @return The track at `index`, or NULL when `index` is out of range.
mano_music_track_t *mano_map_music_at(mano_map_t *map_data, size_t index);

/// @param map_data Map to read; may be NULL.
/// @param index Track position.
/// @return The track at `index`, or NULL when `index` is out of range.
const mano_music_track_t *mano_map_music_const_at(const mano_map_t *map_data,
                                                  size_t index);

/// @param map_data Map to read; may be NULL.
/// @return The scene count, or zero for NULL.
size_t mano_map_scene_count(const mano_map_t *map_data);

/// @param map_data Map to read; may be NULL.
/// @return The track count, or zero for NULL.
size_t mano_map_music_count(const mano_map_t *map_data);

#endif // MANO_GAME_DATA_MAP_H
