#ifndef MANO_GAME_DATA_PACKAGE_EXPORTER_H
#define MANO_GAME_DATA_PACKAGE_EXPORTER_H

#include <stddef.h>

#include "manotete/game/data/package.h"
#include "manotete/game/data/package_types.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_store mano_store_t;

/// Writes one entity package: its manifest plus every asset file the manifest
/// lists, staged through a temporary file so a failed write leaves the previous
/// package standing.
/// @param data Store holding the in-memory library and its documents.
/// @param root Entity folder prefix every packaged asset must sit under.
/// @param root_size Byte count of `root`.
/// @param entity_file Document file of the entity, relative to `root`.
/// @param entity_file_size Byte count of `entity_file`.
/// @param info Manifest identity (`kind`, `id`, `name`) of the entity.
/// @param extra_assets Further files to package, relative to the user
/// directory; an empty entry names no file and is skipped.
/// @param output_path Destination archive or content URI.
/// @param output_path_size Byte count of `output_path`.
/// @return The localized outcome; `ok` when the package landed.
mano_package_result_t mano_package_exporter_write_entity(
    const mano_store_t *data, const char *root, size_t root_size,
    const char *entity_file, size_t entity_file_size,
    const mano_package_info_t *info, const mano_asset_list_t *extra_assets,
    const char *output_path, size_t output_path_size);

#endif // MANO_GAME_DATA_PACKAGE_EXPORTER_H
