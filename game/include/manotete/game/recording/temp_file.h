#ifndef MANO_GAME_RECORDING_TEMP_FILE_H
#define MANO_GAME_RECORDING_TEMP_FILE_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// One staged file a scope owns: the path it still holds is its deletion claim,
/// so only `mano_temp_file_destroy` removes the file and only a commit step
/// releases the path before that.
typedef struct mano_temp_file mano_temp_file_t;

/// Creates a staged-file owner holding `path` (copied); NULL on allocation
/// failure. An empty path holds no claim.
mano_temp_file_t *mano_temp_file_create(const char *path, size_t path_size);

/// Removes the owned file when still claimed and releases `file`; NULL is a
/// no-op.
void mano_temp_file_destroy(mano_temp_file_t *file);

/// Replaces the claim with a copy of `path`, removing the previous claim's file
/// first.
/// @return OK or ERR_ALLOC; on failure the previous claim is unchanged.
mano_status_t mano_temp_file_set(mano_temp_file_t *file, const char *path,
                                 size_t path_size);

/// Keeps the staged file at the path a successful rename moved away.
void mano_temp_file_release(mano_temp_file_t *file);

/// @return The borrowed owned path, empty when no claim is held.
const char *mano_temp_file_path(const mano_temp_file_t *file);

#endif // MANO_GAME_RECORDING_TEMP_FILE_H
