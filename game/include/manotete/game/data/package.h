#ifndef MANO_GAME_DATA_PACKAGE_H
#define MANO_GAME_DATA_PACKAGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/package_types.h"

typedef struct mano_store mano_store_t;

/// Releases the error text of `result`; NULL is a no-op.
/// @param result Result to clear.
void mano_package_result_destroy(mano_package_result_t *result);

/// Releases the info strings and error text of `result`; NULL is a no-op.
/// @param result Result to clear.
void mano_package_probe_result_destroy(mano_package_probe_result_t *result);

/// Releases the owned strings of `info`; NULL is a no-op.
/// @param info Info to clear.
void mano_package_info_destroy(mano_package_info_t *info);

/// Reads only the manifest of a package.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @return The probe outcome; error is localized and owned, NULL on success.
mano_package_probe_result_t
mano_package_probe_package(const char *package_path, size_t package_path_size);

/// @param data Store holding the library; must not be NULL.
/// @param target Map to export; must not be NULL.
/// @param output_path Destination archive or content URI.
/// @param output_path_size Byte count of `output_path`.
/// @return The outcome; error is localized and owned, NULL on success.
mano_package_result_t mano_package_export_map(const mano_store_t *data,
                                              const mano_map_t *target,
                                              const char *output_path,
                                              size_t output_path_size);

/// @param data Store holding the library; must not be NULL.
/// @param target Character to export; must not be NULL.
/// @param output_path Destination archive or content URI.
/// @param output_path_size Byte count of `output_path`.
/// @return The outcome; error is localized and owned, NULL on success.
mano_package_result_t
mano_package_export_character(const mano_store_t *data,
                              const mano_character_t *target,
                              const char *output_path, size_t output_path_size);

/// Imports a map package, replacing an existing map only when allowed.
/// @param data Store holding the library; must not be NULL.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param overwrite True when an existing entity may be replaced.
/// @param imported_id Receives the display name the entity landed under;
/// owned, NULL on failure.
/// @return The outcome; error is localized and owned, NULL on success.
mano_package_result_t mano_package_import_map(const mano_store_t *data,
                                              const char *package_path,
                                              size_t package_path_size,
                                              bool overwrite,
                                              char **imported_id);

/// Imports a character package, replacing an existing character only when
/// allowed.
/// @param data Store holding the library; must not be NULL.
/// @param package_path Borrowed archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param overwrite True when an existing entity may be replaced.
/// @param imported_id Receives the display name the entity landed under;
/// owned, NULL on failure.
/// @return The outcome; error is localized and owned, NULL on success.
mano_package_result_t mano_package_import_character(const mano_store_t *data,
                                                    const char *package_path,
                                                    size_t package_path_size,
                                                    bool overwrite,
                                                    char **imported_id);

#endif // MANO_GAME_DATA_PACKAGE_H
