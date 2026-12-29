#ifndef MANO_GAME_RECORDING_TEMP_DIRECTORY_H
#define MANO_GAME_RECORDING_TEMP_DIRECTORY_H

#include <stddef.h>

/// One staged directory a scope owns: the path it still holds is its deletion
/// claim, so only `mano_temp_directory_destroy` removes the tree and only a
/// commit step releases the path before that.
typedef struct mano_temp_directory mano_temp_directory_t;

/// Creates a staged-directory owner holding `path` (copied); NULL on failure.
mano_temp_directory_t *mano_temp_directory_create(const char *path,
                                                  size_t path_size);

/// Removes the owned tree when still claimed and releases `directory`; NULL is
/// a no-op.
void mano_temp_directory_destroy(mano_temp_directory_t *directory);

/// Keeps the staged directory at the path a successful rename moved away.
void mano_temp_directory_release(mano_temp_directory_t *directory);

/// @return The borrowed owned path, empty when no claim is held.
const char *mano_temp_directory_path(const mano_temp_directory_t *directory);

#endif // MANO_GAME_RECORDING_TEMP_DIRECTORY_H
