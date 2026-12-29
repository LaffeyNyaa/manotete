#ifndef MANO_GAME_RECORDING_MANIFEST_H
#define MANO_GAME_RECORDING_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/recording/manifest_types.h"

/// Initializes `manifest` with empty owned texts and version fields set to
/// zero.
void mano_manifest_init(mano_manifest_t *manifest);

/// Releases the owned texts of `manifest` and resets it; NULL is a no-op.
void mano_manifest_destroy(mano_manifest_t *manifest);

/// Replaces `manifest` with a deep copy of `source`.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_manifest_clone(mano_manifest_t *manifest,
                                  const mano_manifest_t *source);

/// Reads the manifest of `directory`; false and an owned localized error in
/// `*error` when it is missing or unreadable.
bool mano_manifest_read(const char *directory, size_t directory_size,
                        mano_manifest_t *out, char **error);

/// The format version recorded in `directory`'s manifest, or false when the
/// manifest cannot be read or names no integer version.
bool mano_manifest_format_version(const char *directory, size_t directory_size,
                                  int *out);

/// Writes the manifest of `directory`, replacing the previous copy in one
/// atomic rename.
bool mano_manifest_write(const char *directory, size_t directory_size,
                         const mano_manifest_t *value, char **error);

#endif // MANO_GAME_RECORDING_MANIFEST_H
