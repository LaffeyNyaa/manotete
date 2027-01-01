#include "manotete/game/script/package_import_io.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/game/script/package_tree_types.h"

#include "locales_embedded.h"

void mano_package_payload_list_destroy(mano_package_payload_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_package_payload_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_manifest_parts_destroy(mano_manifest_parts_t *parts) {
    if (parts == NULL) {
        return;
    }

    mano_json_destroy(parts->script);
    mano_json_destroy(parts->map);
    mano_json_destroy(parts->assets);
    parts->script = NULL;
    parts->map = NULL;
    parts->assets = NULL;
    parts->version = 0;
}

void mano_imported_map_ids_destroy(mano_imported_map_ids_t *ids) {
    if (ids == NULL) {
        return;
    }

    free(ids->old_id);
    free(ids->new_id);
    ids->old_id = NULL;
    ids->new_id = NULL;
}

void mano_pending_write_list_destroy(mano_pending_write_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_pending_write_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_package_payload_destroy(mano_package_payload_t *payload) {
    if (payload == NULL) {
        return;
    }

    free(payload->path);
    free(payload->data);
    payload->path = NULL;
    payload->data = NULL;
    payload->size = 0U;
}

static bool mano_import_payload_push(mano_package_payload_list_t *list,
                                     const char *path, size_t path_size,
                                     const uint8_t *data, size_t size) {
    if (mano_list_reserve((void **)&list->items, &list->capacity,
                          list->count + 1U,
                          sizeof(mano_package_payload_t)) != MANO_OK) {
        return false;
    }

    mano_package_payload_t *payload = &list->items[list->count];
    payload->path = malloc(path_size + 1U);
    payload->data = malloc(size != 0U ? size : 1U);

    if (payload->path == NULL || payload->data == NULL) {
        mano_package_payload_destroy(payload);
        return false;
    }

    if (path_size != 0U) {
        memcpy(payload->path, path, path_size);
    }

    payload->path[path_size] = '\0';

    if (size != 0U) {
        memcpy(payload->data, data, size);
    }

    payload->size = size;
    ++list->count;

    return true;
}

static bool mano_import_payload_has(const mano_package_payload_list_t *list,
                                    const char *path, size_t path_size) {
    for (size_t index = 0; index < list->count; ++index) {
        if (strlen(list->items[index].path) == path_size &&
            memcmp(list->items[index].path, path, path_size) == 0) {
            return true;
        }
    }

    return false;
}

static bool mano_import_string_has(const mano_string_list_t *list,
                                   const char *text, size_t size) {
    for (size_t index = 0; index < list->count; ++index) {
        if (strlen(list->items[index]) == size &&
            memcmp(list->items[index], text, size) == 0) {
            return true;
        }
    }

    return false;
}

static mano_json_t *mano_import_json_clone(const mano_json_t *source) {
    if (source == NULL) {
        return NULL;
    }

    const mano_text_result_t dumped = mano_json_dump(source);
    mano_json_t *copy = NULL;

    if (dumped.status == MANO_OK) {
        (void)mano_json_parse(dumped.text, strlen(dumped.text), &copy);
        free(dumped.text);
    }

    return copy;
}

bool mano_package_import_io_read_package_manifest(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, mano_archive_entry_list_t **entries,
    mano_manifest_parts_t *parts) {
    if (data == NULL || package_path == NULL || entries == NULL ||
        parts == NULL) {
        return false;
    }

    *entries = NULL;
    parts->version = 0;
    parts->script = NULL;
    parts->map = NULL;
    parts->assets = NULL;

    char *temporary = NULL;

    if (mano_file_io_is_content_uri(package_path, package_path_size)) {
        const char *user_dir = mano_store_user_dir(data);
        const char *prefix = ".manotete_uri_read_";
        const size_t prefix_size = strlen(prefix);
        const mano_text_result_t token = mano_file_random_token(16U);

        if (token.status != MANO_OK) {
            return false;
        }

        const size_t name_size = prefix_size + 16U;
        char *name = malloc(name_size + 1U);

        if (name == NULL) {
            free(token.text);
            return false;
        }

        memcpy(name, prefix, prefix_size);
        memcpy(name + prefix_size, token.text, 16U);
        name[name_size] = '\0';
        free(token.text);

        const mano_text_result_t joined =
            mano_file_join(user_dir, strlen(user_dir), name, name_size);

        free(name);

        if (joined.status != MANO_OK) {
            return false;
        }

        temporary = joined.text;

        const mano_file_path_pair_t pair = {
            .source = package_path,
            .source_size = package_path_size,
            .destination = temporary,
            .destination_size = strlen(temporary),
        };

        if (mano_file_io_copy_stream(&pair) != MANO_OK) {
            (void)mano_file_io_remove(temporary, strlen(temporary));
            free(temporary);
            return false;
        }
    }

    const char *local = temporary != NULL ? temporary : package_path;

    const size_t local_size =
        temporary != NULL ? strlen(temporary) : package_path_size;

    mano_archive_entry_list_t *read_entries = NULL;

    const mano_status_t opened =
        mano_archive_read(local, local_size, &read_entries);

    if (temporary != NULL) {
        (void)mano_file_io_remove(temporary, strlen(temporary));
        free(temporary);
    }

    if (opened != MANO_OK) {
        return false;
    }

    const mano_archive_entry_t *manifest_entry = NULL;

    for (size_t index = 0; index < mano_archive_entry_list_count(read_entries);
         ++index) {
        const mano_archive_entry_t *entry =
            mano_archive_entry_list_at(read_entries, index);

        if (entry != NULL &&
            strcmp(entry->name, MANO_SCRIPT_MANIFEST_NAME) == 0) {
            manifest_entry = entry;
            break;
        }
    }

    if (manifest_entry == NULL) {
        mano_archive_entry_list_destroy(read_entries);
        return false;
    }

    mano_json_t *manifest = NULL;

    const mano_status_t parsed =
        mano_json_parse((const char *)manifest_entry->data,
                        manifest_entry->data_size, &manifest);

    if (parsed != MANO_OK || manifest->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(manifest);
        mano_archive_entry_list_destroy(read_entries);
        return false;
    }

    const mano_json_t *version = mano_json_get(manifest, "version", 7U);
    const mano_json_t *script = mano_json_get(manifest, "script", 6U);

    if (version == NULL || version->kind != MANO_JSON_NUMBER ||
        script == NULL || script->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(manifest);
        mano_archive_entry_list_destroy(read_entries);
        return false;
    }

    const int version_number = (int)version->value.number;

    if (version_number != MANO_SCRIPT_PACKAGE_VERSION &&
        version_number != MANO_SCRIPT_PACKAGE_VERSION_V1) {
        mano_json_destroy(manifest);
        mano_archive_entry_list_destroy(read_entries);
        return false;
    }

    if (version_number == MANO_SCRIPT_PACKAGE_VERSION_V1) {
        const mano_json_t *map = mano_json_get(manifest, "map", 3U);
        const mano_json_t *assets = mano_json_get(manifest, "assets", 6U);

        if (map == NULL || map->kind != MANO_JSON_OBJECT || assets == NULL ||
            assets->kind != MANO_JSON_ARRAY) {
            mano_json_destroy(manifest);
            mano_archive_entry_list_destroy(read_entries);
            return false;
        }

        parts->map = mano_import_json_clone(map);
        parts->assets = mano_import_json_clone(assets);
    }

    parts->script = mano_import_json_clone(script);
    parts->version = version_number;
    mano_json_destroy(manifest);

    if (parts->script == NULL ||
        (version_number == MANO_SCRIPT_PACKAGE_VERSION_V1 &&
         (parts->map == NULL || parts->assets == NULL))) {
        mano_manifest_parts_destroy(parts);
        mano_archive_entry_list_destroy(read_entries);
        return false;
    }

    *entries = read_entries;

    return true;
}

mano_script_package_result_t
mano_package_import_io_validate_import_name(const mano_store_t *data,
                                            const char *destination,
                                            size_t destination_size) {
    if (destination_size == 0U) {
        return mano_script_package_fail(mano_i18n_embedded_key_errNameEmpty);
    }

    if (!mano_name_usable(destination, destination_size)) {
        return mano_script_package_fail_named(
            mano_i18n_embedded_key_packageErrorName, destination,
            destination_size);
    }

    bool taken = !mano_script_name_available(data, destination,
                                             destination_size, false, 0U);

    if (!taken) {
        const char *user_dir = mano_store_user_dir(data);
        const char *folder = "scripts/";
        const size_t folder_size = strlen(folder);
        char *relative = malloc(folder_size + destination_size + 1U);

        if (relative == NULL) {
            return mano_script_package_fail(
                mano_i18n_embedded_key_scriptErrorSave);
        }

        memcpy(relative, folder, folder_size);
        memcpy(relative + folder_size, destination, destination_size);
        relative[folder_size + destination_size] = '\0';

        const mano_text_result_t path =
            mano_file_join(user_dir, strlen(user_dir), relative,
                           folder_size + destination_size);

        bool exists = false;

        if (path.status == MANO_OK) {
            (void)mano_file_io_exists(path.text, strlen(path.text), &exists);
            free(path.text);
        }

        free(relative);
        taken = exists;
    }

    if (taken) {
        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorNameTaken);
    }

    const mano_script_package_result_t ok = {true, NULL};

    return ok;
}

void mano_package_import_io_read_map_ids(const mano_json_t *map_root,
                                         mano_imported_map_ids_t *out) {
    if (out == NULL) {
        return;
    }

    free(out->old_id);
    free(out->new_id);
    out->old_id = NULL;
    out->new_id = NULL;

    if (map_root == NULL || map_root->kind != MANO_JSON_OBJECT) {
        return;
    }

    const mano_json_t *id = mano_json_get(map_root, "id", 2U);

    if (id != NULL && id->kind == MANO_JSON_STRING) {
        (void)mano_text_copy(id->text, id->text_size, &out->old_id);
    }

    const mano_json_t *name = mano_json_get(map_root, "name", 4U);

    if (name != NULL && name->kind == MANO_JSON_STRING) {
        const mano_text_result_t trimmed =
            mano_name_trim(name->text, name->text_size);

        if (trimmed.status == MANO_OK) {
            out->new_id = trimmed.text;
        }
    }
}

bool mano_package_import_io_collect_import_assets(
    const mano_json_t *assets_root, const mano_archive_entry_list_t *entries,
    const mano_package_payload_list_t *payloads) {
    if (assets_root == NULL || assets_root->kind != MANO_JSON_ARRAY ||
        entries == NULL || payloads == NULL) {
        return false;
    }

    mano_string_list_t seen = {NULL, 0U, 0U};
    const size_t prefix_size = strlen(MANO_SCRIPT_ASSET_PREFIX);
    bool ok = true;

    for (const mano_json_t *item = assets_root->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_STRING ||
            !mano_archive_safe_relative(item->text, item->text_size)) {
            ok = false;
            break;
        }

        if (mano_import_string_has(&seen, item->text, item->text_size)) {
            continue;
        }

        const size_t name_size = prefix_size + item->text_size;
        char *entry_name = malloc(name_size + 1U);

        if (entry_name == NULL) {
            ok = false;
            break;
        }

        memcpy(entry_name, MANO_SCRIPT_ASSET_PREFIX, prefix_size);
        memcpy(entry_name + prefix_size, item->text, item->text_size);
        entry_name[name_size] = '\0';

        const mano_archive_entry_t *asset = NULL;

        for (size_t index = 0; index < mano_archive_entry_list_count(entries);
             ++index) {
            const mano_archive_entry_t *candidate =
                mano_archive_entry_list_at(entries, index);

            if (candidate != NULL && strcmp(candidate->name, entry_name) == 0) {
                asset = candidate;
                break;
            }
        }

        free(entry_name);

        if (asset == NULL ||
            !mano_import_payload_push(payloads, item->text, item->text_size,
                                      asset->data, asset->data_size)) {
            ok = false;
            break;
        }

        if (mano_list_reserve((void **)&seen.items, &seen.capacity,
                              seen.count + 1U, sizeof(char *)) != MANO_OK) {
            ok = false;
            break;
        }

        char *seen_copy = NULL;

        if (mano_text_copy(item->text, item->text_size, &seen_copy) !=
            MANO_OK) {
            ok = false;
            break;
        }

        seen.items[seen.count++] = seen_copy;
    }

    mano_string_list_destroy(&seen);

    return ok;
}

bool mano_package_import_io_collect_tree_payloads(
    const mano_archive_entry_list_t *entries,
    const mano_package_payload_list_t *payloads) {
    if (entries == NULL || payloads == NULL) {
        return false;
    }

    const size_t prefix_size = strlen(MANO_SCRIPT_DATA_PREFIX);

    for (size_t index = 0; index < mano_archive_entry_list_count(entries);
         ++index) {
        const mano_archive_entry_t *item =
            mano_archive_entry_list_at(entries, index);

        if (item == NULL || item->name_size <= prefix_size ||
            memcmp(item->name, MANO_SCRIPT_DATA_PREFIX, prefix_size) != 0) {
            continue;
        }

        const char *relative = item->name + prefix_size;
        const size_t relative_size = item->name_size - prefix_size;

        if (!mano_archive_safe_relative(relative, relative_size)) {
            return false;
        }

        if (mano_import_payload_has(payloads, relative, relative_size)) {
            continue;
        }

        if (!mano_import_payload_push(payloads, relative, relative_size,
                                      item->data, item->data_size)) {
            return false;
        }
    }

    return true;
}
