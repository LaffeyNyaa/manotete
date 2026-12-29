#ifndef MANO_GAME_UI_ASSET_PATH_H
#define MANO_GAME_UI_ASSET_PATH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"

typedef struct mano_game mano_game_t;

/// @return 64-bit FNV-1a hash of `size` bytes at `path`, for asset-path memos.
uint64_t mano_asset_path_hash(const char *path, size_t size);

/// @return True when `path` already is an absolute cache key, as session
/// assets such as role previews and the room thumbnail arrive as.
bool mano_is_absolute_asset_path(const char *path, size_t size);

/// Resolves `relative` against the game's user directory.
/// @return OK and the owned absolute path, which the caller frees.
mano_text_result_t mano_asset_path_resolve(const mano_game_t *game,
                                           const char *relative,
                                           size_t relative_size);

#endif // MANO_GAME_UI_ASSET_PATH_H
