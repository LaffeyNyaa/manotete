#ifndef MANO_GAME_DATA_PACKAGE_IMPORTER_H
#define MANO_GAME_DATA_PACKAGE_IMPORTER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/package.h"
#include "manotete/game/data/package_types.h"

typedef struct mano_store mano_store_t;

/// Imports one entity package: it stages the assets beside the library,
/// rewrites the entity document to the display name it lands under, and swaps
/// the staged folder in only once every file is in place.
/// @param data Store holding the in-memory library and its documents.
/// @param package_path Read-only archive path or content URI.
/// @param package_path_size Byte count of `package_path`.
/// @param overwrite True when an existing entity may be replaced.
/// @param imported_id Receives the display name the entity landed under;
/// owned, NULL on failure.
/// @param expected Package kind the archive must carry.
/// @param target Library folder and document file of that kind.
/// @return The localized outcome; `ok` when the entity landed.
mano_package_result_t mano_package_importer_import_entity(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, bool overwrite, char **imported_id,
    mano_package_kind_t expected, mano_package_slot_t target);

#endif // MANO_GAME_DATA_PACKAGE_IMPORTER_H
