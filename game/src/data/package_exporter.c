#include "manotete/game/data/package_exporter.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

static bool add_asset(mano_asset_list_t *paths, const char *relative) {
    if (relative == NULL || relative[0] == '\0') {
        return true;
    }

    const size_t size = strlen(relative);

    for (size_t index = 0U; index < paths->count; ++index) {
        if (strlen(paths->items[index]) == size &&
            memcmp(paths->items[index], relative, size) == 0) {
            return true;
        }
    }

    char *copy = NULL;

    if (mano_text_copy(relative, size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&paths->items, &paths->capacity,
                          paths->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    paths->items[paths->count] = copy;
    paths->count += 1U;
    return true;
}

static mano_package_result_t fail(const char *key) {
    return (mano_package_result_t){false, mano_package_io_fail(key)};
}

static bool set_json_field(mano_json_t *object, const char *key,
                           mano_json_t *child) {
    if (child == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static mano_package_result_t
write_package(const mano_store_t *data, const char *output_path,
              size_t output_path_size, const mano_package_info_t *info,
              const mano_asset_list_t *asset_paths) {
    mano_archive_entry_list_t *entries = mano_archive_entry_list_create();
    mano_json_t *listed = mano_json_create_array();

    if (entries == NULL || listed == NULL) {
        mano_archive_entry_list_destroy(entries);
        mano_json_destroy(listed);
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    bool ok = true;

    for (size_t index = 0U; index < asset_paths->count; ++index) {
        const char *relative = asset_paths->items[index];
        const size_t relative_size = strlen(relative);

        const mano_text_result_t full =
            mano_store_path(data, relative, relative_size);

        const mano_bytes_result_t bytes =
            full.status == MANO_OK
                ? mano_file_io_read(full.text, strlen(full.text))
                : (mano_bytes_result_t){MANO_ERR_IO, NULL, 0U};

        free(full.text);

        if (bytes.status != MANO_OK) {
            ok = false;
            break;
        }

        const size_t name_size =
            sizeof(MANO_PACKAGE_ASSET_PREFIX) - 1U + relative_size;

        char *name = malloc(name_size + 1U);

        if (name == NULL) {
            free(bytes.data);
            ok = false;
            break;
        }

        memcpy(name, MANO_PACKAGE_ASSET_PREFIX,
               sizeof(MANO_PACKAGE_ASSET_PREFIX) - 1U);

        memcpy(name + sizeof(MANO_PACKAGE_ASSET_PREFIX) - 1U, relative,
               relative_size);

        name[name_size] = '\0';

        const bool appended =
            mano_archive_entry_list_append(entries, name, name_size, bytes.data,
                                           bytes.size, NULL) == MANO_OK;

        free(name);
        free(bytes.data);

        if (!appended || mano_json_array_push(
                             listed, mano_json_create_string(
                                         relative, relative_size)) != MANO_OK) {
            ok = false;
            break;
        }
    }

    if (ok) {
        const char *kind_text =
            info->kind == MANO_PACKAGE_KIND_MAP ? "map" : "character";

        mano_json_t *manifest = mano_json_create_object();

        ok =
            manifest != NULL &&
            set_json_field(
                manifest, "version",
                mano_json_create_number((double)MANO_PACKAGE_VERSION)) &&
            set_json_field(
                manifest, "kind",
                mano_json_create_string(kind_text, strlen(kind_text))) &&
            set_json_field(
                manifest, "id",
                mano_json_create_string(
                    info->id, info->id != NULL ? strlen(info->id) : 0U)) &&
            set_json_field(manifest, "name",
                           mano_json_create_string(
                               info->name,
                               info->name != NULL ? strlen(info->name) : 0U)) &&
            set_json_field(manifest, "assets", listed);

        if (ok) {
            listed = NULL;
            const mano_text_result_t text = mano_json_dump(manifest);

            ok = text.status == MANO_OK &&
                 mano_archive_entry_list_append(
                     entries, MANO_PACKAGE_MANIFEST_NAME,
                     sizeof(MANO_PACKAGE_MANIFEST_NAME) - 1U,
                     (const uint8_t *)text.text,
                     text.text != NULL ? strlen(text.text) : 0U,
                     NULL) == MANO_OK;

            free(text.text);
        }

        mano_json_destroy(manifest);
    }

    mano_json_destroy(listed);

    if (!ok) {
        mano_archive_entry_list_destroy(entries);
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    if (mano_file_io_is_content_uri(output_path, output_path_size)) {
        const mano_text_result_t temporary = mano_package_io_temporary_path(
            ".manotete_uri_write_", sizeof(".manotete_uri_write_") - 1U);

        const bool written =
            temporary.status == MANO_OK &&
            mano_archive_write(temporary.text, strlen(temporary.text),
                               entries) == MANO_OK &&
            mano_file_io_copy(&(mano_file_path_pair_t){
                temporary.text, strlen(temporary.text), output_path,
                output_path_size}) == MANO_OK;

        if (temporary.status == MANO_OK) {
            (void)mano_file_io_remove_quiet(temporary.text,
                                            strlen(temporary.text));

            free(temporary.text);
        }

        mano_archive_entry_list_destroy(entries);
        return written ? (mano_package_result_t){true, NULL}
                       : fail(mano_i18n_embedded_key_packageErrorSave);
    }

    if (!mano_package_io_ensure_parent(output_path, output_path_size)) {
        mano_archive_entry_list_destroy(entries);
        return fail(mano_i18n_embedded_key_packageErrorSave);
    }

    const mano_text_result_t temporary =
        mano_file_temp_path(output_path, output_path_size);

    if (temporary.status != MANO_OK ||
        mano_archive_write(temporary.text, strlen(temporary.text), entries) !=
            MANO_OK) {
        if (temporary.status == MANO_OK) {
            (void)mano_file_io_remove_quiet(temporary.text,
                                            strlen(temporary.text));

            free(temporary.text);
        }

        mano_archive_entry_list_destroy(entries);
        return fail(mano_i18n_embedded_key_packageErrorSave);
    }

    const bool renamed = mano_file_io_rename(&(mano_file_path_pair_t){
                             temporary.text, strlen(temporary.text),
                             output_path, output_path_size}) == MANO_OK;

    if (!renamed) {
        (void)mano_file_io_remove_quiet(temporary.text, strlen(temporary.text));
    }

    free(temporary.text);
    mano_archive_entry_list_destroy(entries);
    return renamed ? (mano_package_result_t){true, NULL}
                   : fail(mano_i18n_embedded_key_packageErrorSave);
}

mano_package_result_t mano_package_exporter_write_entity(
    const mano_store_t *data, const char *root, size_t root_size,
    const char *entity_file, size_t entity_file_size,
    const mano_package_info_t *info, const mano_asset_list_t *extra_assets,
    const char *output_path, size_t output_path_size) {
    if (data == NULL || root == NULL || entity_file == NULL || info == NULL ||
        extra_assets == NULL || output_path == NULL) {
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    char *document = malloc(root_size + entity_file_size + 1U);

    if (document == NULL) {
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    memcpy(document, root, root_size);
    memcpy(document + root_size, entity_file, entity_file_size);
    document[root_size + entity_file_size] = '\0';

    mano_asset_list_t paths = {NULL, 0U, 0U};
    bool ok = add_asset(&paths, document);
    free(document);

    for (size_t index = 0U; ok && index < extra_assets->count; ++index) {
        const char *relative = extra_assets->items[index];

        if (relative == NULL || relative[0] == '\0') {
            continue;
        }

        if (!mano_package_io_is_entity_asset(relative, strlen(relative), root,
                                             root_size)) {
            ok = false;
            break;
        }

        ok = add_asset(&paths, relative);
    }

    if (!ok) {
        for (size_t index = 0U; index < paths.count; ++index) {
            free(paths.items[index]);
        }

        free(paths.items);
        return fail(mano_i18n_embedded_key_packageErrorAsset);
    }

    const mano_package_result_t result =
        write_package(data, output_path, output_path_size, info, &paths);

    for (size_t index = 0U; index < paths.count; ++index) {
        free(paths.items[index]);
    }

    free(paths.items);
    return result;
}
