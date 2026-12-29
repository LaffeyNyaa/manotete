#ifndef MANO_GAME_RECORDING_RECORDING_RECOVERY_H
#define MANO_GAME_RECORDING_RECORDING_RECOVERY_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/manifest_types.h"

/// Finishes a recording an interrupted session left behind: rebuilds its
/// manifest from the journal and writes the done marker.
/// @param directory Recording directory to finalize.
/// @param name Recording name written into the repaired manifest.
/// @param partial Manifest read earlier, or NULL when none was.
/// @param out Filled with the repaired manifest only on success.
/// @param error Optional owned localized reason on failure; caller frees.
bool mano_recording_recovery_finalize(const char *directory,
                                      size_t directory_size, const char *name,
                                      size_t name_size,
                                      const mano_manifest_t *partial,
                                      mano_manifest_t *out, char **error);

#endif // MANO_GAME_RECORDING_RECORDING_RECOVERY_H
