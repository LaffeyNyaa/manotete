#ifndef MANO_GAME_SCRIPT_PACKAGE_H
#define MANO_GAME_SCRIPT_PACKAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

typedef struct mano_store mano_store_t;
typedef struct mano_script_document mano_script_document_t;

/// The suffix an exported script package carries.
#define MANO_SCRIPT_PACKAGE_EXTENSION ".manotetescript"

/// Result of a script package operation; `error` is localized, owned and NULL
/// on success.
typedef struct mano_script_package_result {
    bool ok;
    char *error;
} mano_script_package_result_t;

/// Releases `result->error` and clears it; NULL is a no-op.
void mano_script_package_result_destroy(mano_script_package_result_t *result);

/// Writes one script and every asset it refers to into a single package.
/// @param data Store holding the library; must not be NULL.
/// @param script Script to export; must not be NULL.
/// @param output_path Destination archive path or content URI.
/// @param output_path_size Byte count of `output_path`.
/// @return Outcome; the caller releases `error`.
mano_script_package_result_t
mano_script_package_export(const mano_store_t *data,
                           const mano_script_document_t *script,
                           const char *output_path, size_t output_path_size);

/// Writes a package under the user directory and hands back the document to
/// add to the store, so a worker can run while the main thread draws.
/// @param data Store holding the library; must not be NULL.
/// @param package_path Package archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param document Receives the imported document on success.
/// @param imported_id Receives the owned script id on success.
/// @return Outcome; the caller releases `error` and `*imported_id`.
mano_script_package_result_t mano_script_package_stage_import(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, mano_script_document_t *document,
    char **imported_id);

/// Imports a package into the user directory and appends the new script.
/// @param data Store to extend; must not be NULL.
/// @param package_path Package archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param imported_id Receives the owned script id on success.
/// @return Outcome; the caller releases `error` and `*imported_id`.
mano_script_package_result_t
mano_script_package_import(const mano_store_t *data, const char *package_path,
                           size_t package_path_size, char **imported_id);

#endif // MANO_GAME_SCRIPT_PACKAGE_H
