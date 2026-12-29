#ifndef MANO_GAME_SCRIPT_PACKAGE_PARTS_H
#define MANO_GAME_SCRIPT_PACKAGE_PARTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/script/package.h"

typedef struct mano_store mano_store_t;
typedef struct mano_map mano_map_t;
typedef struct mano_script_document mano_script_document_t;

/// Version 2 packages carry the script's own folder tree under `data/`;
/// version 1 packages carried a flat asset list.
#define MANO_SCRIPT_PACKAGE_VERSION 2
#define MANO_SCRIPT_PACKAGE_VERSION_V1 1
#define MANO_SCRIPT_MANIFEST_NAME "manifest.json"
#define MANO_SCRIPT_ASSET_PREFIX "assets/"
#define MANO_SCRIPT_DATA_PREFIX "data/"

/// One file an import replaces, kept so a later failure can restore it or
/// delete a file that did not exist before.
typedef struct mano_pending_write {
    char *path;
    bool had_original;
    uint8_t *original;
    size_t size;
} mano_pending_write_t;

/// Releases the owned members of `write`.
/// @param write Entry to clear; NULL is a no-op.
void mano_pending_write_destroy(mano_pending_write_t *write);

/// Builds a failed outcome from a NUL-terminated catalog key.
/// @param key Localized catalog key.
/// @return Failed result with owned localized error text.
mano_script_package_result_t mano_script_package_fail(const char *key);

/// Builds a failed outcome from a NUL-terminated catalog template and a name.
/// @param key Localized catalog template.
/// @param name Borrowed name to render into the template.
/// @param name_size Byte count of `name`.
/// @return Failed result with owned localized error text.
mano_script_package_result_t mano_script_package_fail_named(const char *key,
                                                            const char *name,
                                                            size_t name_size);

/// Creates parent directories and writes `size` bytes at `path` atomically.
/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @param data Borrowed payload; may be NULL when `size` is zero.
/// @param size Byte count of `data`.
/// @return True when the file landed.
bool mano_script_package_write_bytes(const char *path, size_t path_size,
                                     const uint8_t *data, size_t size);

/// Reads the script document out of a package's JSON manifest.
/// @param root JSON object carrying the script document; must not be NULL.
/// @param out Receives the decoded document, replacing its contents.
/// @return True when `root` was a well-formed script object.
bool mano_script_package_document_from_json(const mano_json_t *root,
                                            mano_script_document_t *out);

/// Serializes one script document as the package's JSON object.
/// @param script Script to write; must not be NULL.
/// @return The owned JSON object, or NULL on allocation failure.
mano_json_t *
mano_script_package_script_to_json(const mano_script_document_t *script);

/// Serializes one bound map as a JSON object, or an empty object for NULL.
/// @param map_data Map to write, or NULL.
/// @return The owned JSON object, or NULL on allocation failure.
mano_json_t *mano_script_package_map_to_json(const mano_map_t *map_data);

/// @param data Store to search; must not be NULL.
/// @param id Borrowed map id.
/// @param id_size Byte count of `id`.
/// @return Borrowed map, or NULL when none matches.
const mano_map_t *mano_script_package_find_map(const mano_store_t *data,
                                               const char *id, size_t id_size);

#endif // MANO_GAME_SCRIPT_PACKAGE_PARTS_H
