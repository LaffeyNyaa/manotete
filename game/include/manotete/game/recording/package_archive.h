#ifndef MANO_GAME_RECORDING_PACKAGE_ARCHIVE_H
#define MANO_GAME_RECORDING_PACKAGE_ARCHIVE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/recording/package_archive_types.h"
#include "manotete/game/recording/temp_file.h"

/// A fresh path under the preferences directory that a staged file may take.
/// @return OK and the owned path, which the caller frees.
mano_text_result_t mano_package_archive_temporary_path(const char *prefix,
                                                       size_t prefix_size);

/// Reads one file into `entries` under `name`.
bool mano_package_archive_add_file_entry(mano_archive_entry_list_t *entries,
                                         const char *name, size_t name_size,
                                         const char *path, size_t path_size);

/// Reads the recording name out of an import manifest; false when the text is
/// not a manifest this build understands. `name` is allocated with malloc.
bool mano_package_archive_parse_import_manifest(const char *text, size_t size,
                                                char **name);

/// Reads every entry of an import archive and the recording name its manifest
/// carries, staging a content URI under `temporary` first.
/// @param entries Receives a fresh owned list on success.
bool mano_package_archive_read_import_entries(
    const char *source, size_t source_size, mano_temp_file_t *temporary,
    mano_archive_entry_list_t **entries, mano_package_entry_result_t *result);

/// Extracts an archive into a fresh, uniquely named directory under `root` and
/// moves it into place only after every entry unpacked.
bool mano_package_archive_extract_import(
    const char *root, size_t root_size, const char *recording,
    size_t recording_size, const mano_archive_entry_list_t *entries,
    mano_package_extract_result_t *result);

/// Recursively adds every file and directory of `directory` to `entries`, with
/// names relative to `base` and directory entries ending in `/`.
bool mano_package_archive_add_directory_entries(
    mano_archive_entry_list_t *entries, const char *directory,
    size_t directory_size, const char *base, size_t base_size);

/// Releases the owned texts of `result` and resets it.
void mano_package_entry_result_destroy(mano_package_entry_result_t *result);

/// Releases the owned texts of `result` and resets it.
void mano_package_extract_result_destroy(mano_package_extract_result_t *result);

#endif // MANO_GAME_RECORDING_PACKAGE_ARCHIVE_H
