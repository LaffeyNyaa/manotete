#ifndef MANO_GAME_DATA_PACKAGE_SHARED_H
#define MANO_GAME_DATA_PACKAGE_SHARED_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/package_types.h"

/// Shared helpers for reading and staging entity packages.
#define MANO_PACKAGE_VERSION 1
#define MANO_PACKAGE_MANIFEST_NAME "manifest.json"
#define MANO_PACKAGE_ASSET_PREFIX "assets/"

/// A localized failure text from `key`, allocated by the callee and freed by
/// the caller with `free`.
/// @param key NUL-terminated catalog key.
/// @return Owned error text, or NULL on allocation failure.
char *mano_package_io_fail(const char *key);

/// A localized failure text taking `name` as its `%s` placeholder.
/// @param key NUL-terminated catalog key.
/// @param name Borrowed name inserted into the template.
/// @param name_size Byte count of `name`.
/// @return Owned error text, or NULL on allocation failure.
char *mano_package_io_fail_named(const char *key, const char *name,
                                 size_t name_size);

/// Creates the folders leading to `file_path`; content URIs never reach here.
/// @param file_path Borrowed path.
/// @param file_path_size Byte count of `file_path`.
/// @return True when the parent directory exists.
bool mano_package_io_ensure_parent(const char *file_path,
                                   size_t file_path_size);

/// A unique staging sibling under the preferences directory; content URIs
/// cannot be written in place, so they are staged and copied over.
/// @param prefix Borrowed staging prefix.
/// @param prefix_size Byte count of `prefix`.
/// @return OK and the owned path, which the caller frees; ERR_INVALID or
/// ERR_ALLOC.
mano_text_result_t mano_package_io_temporary_path(const char *prefix,
                                                  size_t prefix_size);

/// Whether `relative` stays inside the archive and names a file under `root`.
/// @param relative Borrowed archive-relative path.
/// @param relative_size Byte count of `relative`.
/// @param root Borrowed entity folder prefix ending in `/`.
/// @param root_size Byte count of `root`.
/// @return True when the path is safe and lies strictly under `root`.
bool mano_package_io_is_entity_asset(const char *relative, size_t relative_size,
                                     const char *root, size_t root_size);

/// Reads the archive, validates its manifest and returns the normalized
/// destination id.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param entries Receives the owned entry list, NULL on failure; caller
/// releases with `mano_archive_entry_list_destroy`.
/// @param manifest Receives the owned manifest node, NULL on failure; caller
/// releases with `mano_json_destroy`.
/// @param info Receives the normalized info on success; caller releases its
/// strings with `mano_package_info_destroy`.
/// @return NULL on success, otherwise owned localized error text the caller
/// frees with `free`.
char *mano_package_io_load_package(const char *package_path,
                                   size_t package_path_size,
                                   mano_archive_entry_list_t **entries,
                                   mano_json_t **manifest,
                                   mano_package_info_t *info);

#endif // MANO_GAME_DATA_PACKAGE_SHARED_H
