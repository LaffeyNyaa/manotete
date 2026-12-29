#ifndef MANO_GAME_SCRIPT_PACKAGE_TREE_H
#define MANO_GAME_SCRIPT_PACKAGE_TREE_H

#include "manotete/engine/core/status.h"
#include "manotete/game/script/package_tree_types.h"

/// Walks one folder depth first, appending each file's '/'-separated path
/// relative to `walk.base`.
/// @param walk Folder to walk and the relative prefix to prepend.
/// @param out Caller-owned list the relative paths are appended to.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t
mano_package_tree_collect_files(const mano_package_tree_walk_t *walk,
                                mano_string_list_t *out);

#endif // MANO_GAME_SCRIPT_PACKAGE_TREE_H
