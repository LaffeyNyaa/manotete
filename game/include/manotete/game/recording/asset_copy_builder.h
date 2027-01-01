#ifndef MANO_GAME_RECORDING_ASSET_COPY_BUILDER_H
#define MANO_GAME_RECORDING_ASSET_COPY_BUILDER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/asset_index.h"
#include "manotete/game/recording/recorder_assets_types.h"

/// Collects the files one recording has to copy, so a definition never lists a
/// file twice and every failure it cannot prevent is reported where it happens.

/// @param path Runtime path the session reports for an asset.
/// @return Owned trailing name after the last separator, or a copy of the whole
/// path when it holds none; caller frees.
char *mano_asset_copy_builder_file_name_of(const char *path, size_t path_size);

/// Appends the copy of `source` under `rel` unless that name is already queued
/// or either side is empty.
/// @return True when queued, false on empty arguments or allocation failure.
bool mano_asset_copy_builder_add_copy(mano_asset_copy_list_t *copies,
                                      const char *source, size_t source_size,
                                      const char *rel, size_t rel_size);

/// Appends the copy of one map asset, falling back to the map's own folder
/// when the session does not know the source under a stored name.
/// @return Owned room-relative name the definition records, empty string when
/// the asset cannot be placed; caller frees.
char *
mano_asset_copy_builder_add_map_asset(const mano_asset_index_t *index,
                                      const char *map_id, size_t map_id_size,
                                      const char *source, size_t source_size,
                                      const mano_asset_copy_list_t *copies);

/// Creates the directory and its parents when `directory` is non-empty.
void mano_asset_copy_builder_make_directories(const char *directory,
                                              size_t directory_size);

/// Reports a copy that failed after it was queued.
void mano_asset_copy_builder_warn_copy_failed(const char *rel, size_t rel_size);

/// Releases every copy in `list` and its item block; NULL is a no-op.
void mano_asset_copy_list_destroy(mano_asset_copy_list_t *list);

#endif // MANO_GAME_RECORDING_ASSET_COPY_BUILDER_H
