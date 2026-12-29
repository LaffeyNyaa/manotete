#ifndef MANO_GAME_RECORDING_ASSET_INDEX_H
#define MANO_GAME_RECORDING_ASSET_INDEX_H

#include <stddef.h>

#include "manotete/game/net/session.h"

/// Where the session keeps each asset it holds: recording a scene, a character
/// or a map asks it for the room-relative name to store a runtime path under.
typedef struct mano_asset_index mano_asset_index_t;

/// Builds the path-to-rel index from `session`'s resource store and owned
/// files; NULL on allocation failure.
mano_asset_index_t *
mano_asset_index_create(const mano_session_context_t *context);

/// Releases the index; NULL is a no-op.
void mano_asset_index_destroy(mano_asset_index_t *index);

/// @return Borrowed room-relative name of `path`, or NULL when the session
/// does not hold it.
const char *mano_asset_index_find(const mano_asset_index_t *index,
                                  const char *path, size_t path_size);

#endif // MANO_GAME_RECORDING_ASSET_INDEX_H
