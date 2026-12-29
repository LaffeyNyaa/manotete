#ifndef MANO_GAME_DATA_SCENE_H
#define MANO_GAME_DATA_SCENE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"

/// Builds an empty scene standing at the origin with no echo.
/// @param out Receives the scene, replacing its contents.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_scene_init(mano_scene_t *out);

/// Releases every string and adjacency entry `scene` owns and clears it to the
/// empty state.
/// @param scene Scene to clear; NULL is a no-op.
void mano_scene_destroy(mano_scene_t *scene);

/// Deep-copies `source`.
/// @param source Scene to copy; must not be NULL.
/// @param out Receives the copy, replacing its contents.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC, which leaves
/// `out` empty.
mano_status_t mano_scene_clone(const mano_scene_t *source, mano_scene_t *out);

/// Links `other` when the current scene does not already name it.
/// @param scene Scene to extend; must not be NULL.
/// @param other Neighbouring scene index.
void mano_scene_add_adjacent(mano_scene_t *scene, size_t other);

/// Drops every entry naming `other`.
/// @param scene Scene to shrink; must not be NULL.
/// @param other Neighbouring scene index.
void mano_scene_remove_adjacent(mano_scene_t *scene, size_t other);

/// Moves the adjacency entry at `from` to `to`; out-of-range or equal indices
/// are ignored.
/// @param scene Scene to reorder; must not be NULL.
/// @param from Entry position to move.
/// @param to Entry position it lands on.
void mano_scene_move_adjacent(mano_scene_t *scene, size_t from, size_t to);

/// @param scene Scene to read; may be NULL.
/// @param other Neighbouring scene index.
/// @return True when the scene's adjacency list names `other`.
bool mano_scene_is_adjacent(const mano_scene_t *scene, size_t other);

/// @param scene Scene to read; may be NULL.
/// @return The adjacency entry count, or zero for NULL.
size_t mano_scene_adjacent_count(const mano_scene_t *scene);

/// @param scene Scene to read; may be NULL.
/// @param index Adjacency entry index.
/// @return The neighbouring scene index at `index`, or -1 when `index` is out
/// of range.
int mano_scene_adjacent_at(const mano_scene_t *scene, size_t index);

#endif // MANO_GAME_DATA_SCENE_H
