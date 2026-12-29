#ifndef MANO_GAME_UI_ASSET_PATH_RESOLVER_H
#define MANO_GAME_UI_ASSET_PATH_RESOLVER_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"

typedef struct mano_game mano_game_t;

/// Memoizes per-frame asset path lookups until the store switches its user
/// directory. The handle is opaque and owns its memo.
typedef struct mano_asset_path_resolver mano_asset_path_resolver_t;

/// @param memo_limit Maximum number of cached paths before the memo clears.
/// @return The new resolver, or NULL on allocation failure.
mano_asset_path_resolver_t *mano_asset_path_resolver_create(size_t memo_limit);

/// Releases `resolver`; NULL is a no-op.
void mano_asset_path_resolver_destroy(mano_asset_path_resolver_t *resolver);

/// @return The absolute path of `relative`, borrowed from `resolver` until the
/// memo clears or `resolver` is destroyed; NULL on failure.
const char *
mano_asset_path_resolver_resolve(mano_asset_path_resolver_t *resolver,
                                 const mano_game_t *game, const char *relative,
                                 size_t relative_size);

#endif // MANO_GAME_UI_ASSET_PATH_RESOLVER_H
