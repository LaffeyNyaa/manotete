#include <stddef.h>

#include "manotete/game/data/package.h"
#include "manotete/game/data/package_importer.h"
#include "manotete/game/data/package_types.h"
#include "manotete/game/data/store.h"

mano_package_result_t mano_package_import_map(const mano_store_t *data,
                                              const char *package_path,
                                              size_t package_path_size,
                                              bool overwrite,
                                              char **imported_id) {
    const mano_package_slot_t slot = {"maps", sizeof("maps") - 1U, "map.json",
                                      sizeof("map.json") - 1U};

    return mano_package_importer_import_entity(
        data, package_path, package_path_size, overwrite, imported_id,
        MANO_PACKAGE_KIND_MAP, slot);
}

mano_package_result_t mano_package_import_character(const mano_store_t *data,
                                                    const char *package_path,
                                                    size_t package_path_size,
                                                    bool overwrite,
                                                    char **imported_id) {
    const mano_package_slot_t slot = {"characters", sizeof("characters") - 1U,
                                      "character.json",
                                      sizeof("character.json") - 1U};

    return mano_package_importer_import_entity(
        data, package_path, package_path_size, overwrite, imported_id,
        MANO_PACKAGE_KIND_CHARACTER, slot);
}
