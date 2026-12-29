#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/package_exporter.h"
#include "manotete/game/data/package_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

static char *entity_root(const char *category, size_t category_size,
                         const char *id) {
    const size_t id_size = id != NULL ? strlen(id) : 0U;
    char *root = malloc(category_size + 1U + id_size + 1U + 1U);

    if (root == NULL) {
        return NULL;
    }

    memcpy(root, category, category_size);
    root[category_size] = '/';
    memcpy(root + category_size + 1U, id, id_size);
    root[category_size + 1U + id_size] = '/';
    root[category_size + 1U + id_size + 1U] = '\0';
    return root;
}

static bool add_asset(mano_asset_list_t *assets, const char *relative) {
    if (relative == NULL || relative[0] == '\0') {
        return true;
    }

    const size_t size = strlen(relative);

    for (size_t index = 0U; index < assets->count; ++index) {
        if (strlen(assets->items[index]) == size &&
            memcmp(assets->items[index], relative, size) == 0) {
            return true;
        }
    }

    char *copy = NULL;

    if (mano_text_copy(relative, size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&assets->items, &assets->capacity,
                          assets->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    assets->items[assets->count] = copy;
    assets->count += 1U;
    return true;
}

static void assets_destroy(mano_asset_list_t *assets) {
    for (size_t index = 0U; index < assets->count; ++index) {
        free(assets->items[index]);
    }

    free(assets->items);
    *assets = (mano_asset_list_t){NULL, 0U, 0U};
}

static bool add_document(mano_asset_list_t *assets, const char *root,
                         size_t root_size, const char *entity_file,
                         size_t entity_file_size) {
    const size_t size = root_size + entity_file_size;
    char *full = malloc(size + 1U);
    bool ok = false;

    if (full != NULL) {
        memcpy(full, root, root_size);
        memcpy(full + root_size, entity_file, entity_file_size);
        full[size] = '\0';
        ok = add_asset(assets, full);
        free(full);
    }

    return ok;
}

static mano_package_result_t fail_alloc(void) {
    return (mano_package_result_t){false, NULL};
}

mano_package_result_t mano_package_export_map(const mano_store_t *data,
                                              const mano_map_t *target,
                                              const char *output_path,
                                              size_t output_path_size) {
    if (data == NULL || target == NULL || output_path == NULL) {
        return fail_alloc();
    }

    char *root = entity_root("maps", sizeof("maps") - 1U, target->id);
    mano_asset_list_t assets = {NULL, 0U, 0U};

    bool ok = root != NULL &&
              add_document(&assets, root, strlen(root), "map.json",
                           sizeof("map.json") - 1U) &&
              add_asset(&assets, target->thumbnail);

    for (size_t index = 0U; ok && index < target->scenes.count; ++index) {
        ok = add_asset(&assets, target->scenes.items[index].image);
    }

    for (size_t index = 0U; ok && index < target->musics.count; ++index) {
        ok = add_asset(&assets, target->musics.items[index].rel);
    }

    const mano_package_info_t info = {MANO_PACKAGE_KIND_MAP, NULL, target->id,
                                      target->name};

    const mano_package_result_t result =
        ok ? mano_package_exporter_write_entity(
                 data, root, strlen(root), "map.json", sizeof("map.json") - 1U,
                 &info, &assets, output_path, output_path_size)
           : fail_alloc();

    assets_destroy(&assets);
    free(root);
    return result;
}

mano_package_result_t mano_package_export_character(
    const mano_store_t *data, const mano_character_t *target,
    const char *output_path, size_t output_path_size) {
    if (data == NULL || target == NULL || output_path == NULL) {
        return fail_alloc();
    }

    char *root =
        entity_root("characters", sizeof("characters") - 1U, target->id);

    mano_asset_list_t assets = {NULL, 0U, 0U};

    bool ok = root != NULL &&
              add_document(&assets, root, strlen(root), "character.json",
                           sizeof("character.json") - 1U) &&
              add_asset(&assets, target->voice);

    for (size_t index = 0U; ok && index < target->expressions.count; ++index) {
        ok = add_asset(&assets, target->expressions.items[index].sprite);
    }

    for (size_t index = 0U; ok && index < target->presets.count; ++index) {
        ok = add_asset(&assets, target->presets.items[index].voice);
    }

    const mano_package_info_t info = {MANO_PACKAGE_KIND_CHARACTER, NULL,
                                      target->id, target->name};

    const mano_package_result_t result =
        ok ? mano_package_exporter_write_entity(
                 data, root, strlen(root), "character.json",
                 sizeof("character.json") - 1U, &info, &assets, output_path,
                 output_path_size)
           : fail_alloc();

    assets_destroy(&assets);
    free(root);
    return result;
}
