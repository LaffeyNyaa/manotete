#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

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
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_import_io.h"
#include "manotete/game/script/package_parts.h"

#include "locales_embedded.h"

static char *mano_import_staging_name(const char *user_dir,
                                      const char *prefix) {
    const size_t prefix_size = strlen(prefix);
    const mano_text_result_t token = mano_file_random_token(16U);
    char *result = NULL;

    if (token.status == MANO_OK) {
        const size_t name_size = prefix_size + 16U;
        char *name = malloc(name_size + 1U);

        if (name != NULL) {
            memcpy(name, prefix, prefix_size);
            memcpy(name + prefix_size, token.text, 16U);
            name[name_size] = '\0';

            const mano_text_result_t joined =
                mano_file_join(user_dir, strlen(user_dir), name, name_size);

            free(name);

            if (joined.status == MANO_OK) {
                result = joined.text;
            }
        }
    }

    free(token.text);

    return result;
}

static void
mano_import_drop_payload_at(const mano_package_payload_list_t *payloads,
                            size_t index) {
    mano_package_payload_destroy(&payloads->items[index]);

    mano_list_remove_at(payloads->items, &payloads->count, index,
                        sizeof(mano_package_payload_t));
}

mano_script_package_result_t mano_script_package_stage_import(
    const mano_store_t *data, const char *package_path,
    size_t package_path_size, mano_script_document_t *document,
    char **imported_id) {
    if (data == NULL || package_path == NULL || document == NULL ||
        imported_id == NULL) {
        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);
    }

    *imported_id = NULL;

    mano_archive_entry_list_t *entries = NULL;
    mano_manifest_parts_t manifest = {0, NULL, NULL, NULL};
    mano_script_document_t imported;
    (void)mano_script_document_init(&imported);

    char *destination = NULL;
    char *old_id = NULL;
    char *temporary = NULL;
    mano_imported_map_ids_t map_ids = {NULL, NULL};
    mano_package_payload_list_t payloads = {NULL, 0U, 0U};
    mano_script_package_result_t failure = {false, NULL};
    bool initialized = false;

    if (!mano_package_import_io_read_package_manifest(
            data, package_path, package_path_size, &entries, &manifest)) {
        failure = mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);

        goto cleanup;
    }

    if (!mano_script_package_document_from_json(manifest.script, &imported)) {
        failure = mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);

        goto cleanup;
    }

    initialized = true;

    const char *imported_name = imported.name != NULL ? imported.name : "";

    const mano_text_result_t trimmed =
        mano_name_trim(imported_name, strlen(imported_name));

    if (trimmed.status != MANO_OK) {
        failure = mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);

        goto cleanup;
    }

    destination = trimmed.text;

    failure = mano_package_import_io_validate_import_name(data, destination,
                                                          strlen(destination));

    if (!failure.ok) {
        goto cleanup;
    }

    mano_package_import_io_read_map_ids(manifest.map, &map_ids);

    if (manifest.version == MANO_SCRIPT_PACKAGE_VERSION_V1 &&
        map_ids.new_id != NULL &&
        !mano_name_usable(map_ids.new_id, strlen(map_ids.new_id))) {
        mano_script_package_result_destroy(&failure);

        failure = mano_script_package_fail_named(
            mano_i18n_embedded_key_packageErrorName, map_ids.new_id,
            strlen(map_ids.new_id));

        goto cleanup;
    }

    bool ok;

    if (manifest.version == MANO_SCRIPT_PACKAGE_VERSION) {
        ok = mano_package_import_io_collect_tree_payloads(entries, &payloads);
    } else {
        ok = mano_package_import_io_collect_import_assets(manifest.assets,
                                                          entries, &payloads);
    }

    if (!ok) {
        failure = mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);

        goto cleanup;
    }

    (void)mano_text_clone(imported.id, &old_id);

    if (manifest.version == MANO_SCRIPT_PACKAGE_VERSION_V1) {
        ok = mano_package_import_io_adopt_import_names(
            &imported, &payloads, destination, strlen(destination),
            map_ids.old_id,
            map_ids.old_id != NULL ? strlen(map_ids.old_id) : 0U,
            map_ids.new_id,
            map_ids.new_id != NULL ? strlen(map_ids.new_id) : 0U);

        // A v1 package named library assets it no longer writes: everything
        // outside the script folder is dropped so it cannot overwrite this
        // machine's own files.
        if (ok) {
            const size_t keep_size =
                strlen("scripts/") + strlen(destination) + 1U;

            char *keep = malloc(keep_size + 1U);

            if (keep == NULL) {
                ok = false;
            } else {
                memcpy(keep, "scripts/", strlen("scripts/"));

                memcpy(keep + strlen("scripts/"), destination,
                       strlen(destination));

                keep[keep_size - 1U] = '/';
                keep[keep_size] = '\0';

                for (size_t index = payloads.count; index != 0U; --index) {
                    if (strncmp(payloads.items[index - 1U].path, keep,
                                keep_size) != 0) {
                        mano_import_drop_payload_at(&payloads, index - 1U);
                    }
                }

                free(keep);
            }
        }
    } else {
        ok = mano_package_import_io_adopt_import_names(
            &imported, &payloads, destination, strlen(destination), NULL, 0U,
            NULL, 0U);

        if (ok) {
            mano_package_import_io_rewrite_snapshot_payloads(
                &payloads, destination, strlen(destination),
                old_id != NULL ? old_id : "",
                old_id != NULL ? strlen(old_id) : 0U);
        }
    }

    if (!ok) {
        failure = mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);

        goto cleanup;
    }

    temporary = mano_import_staging_name(mano_store_user_dir(data),
                                         ".manotetescript_import_");

    if (temporary == NULL ||
        mano_file_io_make_dir(temporary, strlen(temporary)) != MANO_OK) {
        failure =
            mano_script_package_fail(mano_i18n_embedded_key_scriptErrorLoad);

        goto cleanup;
    }

    if (!mano_package_import_io_assemble_import(
            temporary, strlen(temporary), &payloads, &imported, destination,
            strlen(destination))) {
        (void)mano_file_io_remove_tree_quiet(temporary, strlen(temporary));

        failure =
            mano_script_package_fail(mano_i18n_embedded_key_scriptErrorLoad);

        goto cleanup;
    }

    if (!mano_package_import_io_commit_import(
            data, temporary, strlen(temporary), &payloads, destination,
            strlen(destination))) {
        (void)mano_file_io_remove_tree_quiet(temporary, strlen(temporary));

        failure =
            mano_script_package_fail(mano_i18n_embedded_key_scriptErrorSave);

        goto cleanup;
    }

    (void)mano_file_io_remove_tree_quiet(temporary, strlen(temporary));

    // The imported snapshot sidecars are already on disk at their rewritten
    // paths, so the document leaves the import with its own cast and map.
    mano_script_snapshot_load(data, &imported);

    mano_script_document_destroy(document);
    *document = imported;
    initialized = false;
    *imported_id = destination;
    destination = NULL;
    failure = (mano_script_package_result_t){true, NULL};

cleanup:
    free(temporary);

    free(old_id);
    free(destination);
    mano_imported_map_ids_destroy(&map_ids);
    mano_package_payload_list_destroy(&payloads);
    mano_manifest_parts_destroy(&manifest);
    mano_archive_entry_list_destroy(entries);

    if (initialized) {
        mano_script_document_destroy(&imported);
    }

    return failure;
}

mano_script_package_result_t
mano_script_package_import(const mano_store_t *data, const char *package_path,
                           size_t package_path_size, char **imported_id) {
    if (data == NULL || imported_id == NULL) {
        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorInvalidPackage);
    }

    mano_script_document_t imported;
    (void)mano_script_document_init(&imported);

    const mano_script_package_result_t result =
        mano_script_package_stage_import(data, package_path, package_path_size,
                                         &imported, imported_id);

    if (!result.ok) {
        mano_script_document_destroy(&imported);
        return result;
    }

    mano_script_list_t *scripts = mano_store_scripts_mut(data);

    if (mano_list_reserve((void **)&scripts->items, &scripts->capacity,
                          scripts->count + 1U,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        mano_script_document_destroy(&imported);
        free(*imported_id);
        *imported_id = NULL;
        return mano_script_package_fail(mano_i18n_embedded_key_scriptErrorSave);
    }

    scripts->items[scripts->count++] = imported;

    return result;
}
