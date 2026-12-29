#ifndef MANO_GAME_RECORDING_PACKAGE_H
#define MANO_GAME_RECORDING_PACKAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/package_archive_types.h"

/// Writes one recording directory into a single self-contained archive. The
/// output may be a content URI. On failure `*error` is allocated with malloc.
bool mano_package_export_archive(const char *directory, size_t directory_size,
                                 const char *output, size_t output_size,
                                 char **error);

/// Unpacks one archive into the recordings root under a fresh, unique name.
/// The input may be a content URI.
bool mano_package_import_archive(const char *source, size_t source_size,
                                 const char *root, size_t root_size,
                                 mano_package_entry_result_t *result);

#endif // MANO_GAME_RECORDING_PACKAGE_H
