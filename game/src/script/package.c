#include "manotete/game/script/package.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/game/script/package_tree.h"

#include "locales_embedded.h"

void mano_script_package_result_destroy(mano_script_package_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->error);
    result->ok = false;
    result->error = NULL;
}

static bool mano_pkg_append_bytes(const mano_archive_entry_list_t *entries,
                                  const char *name, size_t name_size,
                                  const uint8_t *data, size_t size) {
    return mano_archive_entry_list_append(entries, name, name_size, data, size,
                                          NULL) == MANO_OK;
}

static bool mano_pkg_append_json(const mano_archive_entry_list_t *entries,
                                 const char *name, size_t name_size,
                                 const mano_json_t *document) {
    const mano_text_result_t dumped = mano_json_dump(document);

    const bool added = dumped.status == MANO_OK &&
                       mano_pkg_append_bytes(entries, name, name_size,
                                             (const uint8_t *)dumped.text,
                                             strlen(dumped.text));

    free(dumped.text);

    return added;
}

static bool mano_pkg_ensure_parent(const char *path, size_t path_size) {
    const mano_text_result_t parent = mano_file_parent_path(path, path_size);

    if (parent.status != MANO_OK) {
        return false;
    }

    const mano_status_t made =
        parent.text[0] != '\0'
            ? mano_file_io_make_dir(parent.text, strlen(parent.text))
            : MANO_OK;

    free(parent.text);

    return made == MANO_OK;
}

mano_script_package_result_t
mano_script_package_export(const mano_store_t *data,
                           const mano_script_document_t *script,
                           const char *output_path, size_t output_path_size) {
    if (data == NULL || script == NULL || output_path == NULL) {
        return mano_script_package_fail(mano_i18n_embedded_key_scriptErrorSave);
    }

    // The package is the script's own folder tree, snapshot sidecars included.
    const char *script_prefix = "scripts/";
    const size_t script_prefix_size = strlen(script_prefix);
    const char *script_id = script->id != NULL ? script->id : "";
    const size_t script_id_size = strlen(script_id);
    const size_t rel_size = script_prefix_size + script_id_size;
    char *script_rel = malloc(rel_size + 1U);

    if (script_rel == NULL) {
        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorAsset);
    }

    memcpy(script_rel, script_prefix, script_prefix_size);
    memcpy(script_rel + script_prefix_size, script_id, script_id_size);
    script_rel[rel_size] = '\0';

    const mano_text_result_t script_root =
        mano_store_path(data, script_rel, rel_size);

    free(script_rel);

    if (script_root.status != MANO_OK || script_root.text == NULL) {
        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorAsset);
    }

    const size_t script_root_size = strlen(script_root.text);
    mano_string_list_t relatives = {NULL, 0U, 0U};

    const mano_package_tree_walk_t walk = {
        .directory = script_root.text,
        .directory_size = script_root_size,
        .base = "",
        .base_size = 0U,
    };

    const mano_status_t collected =
        mano_package_tree_collect_files(&walk, &relatives);

    if (collected != MANO_OK) {
        mano_string_list_destroy(&relatives);
        free(script_root.text);

        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorAsset);
    }

    mano_archive_entry_list_t *entries = mano_archive_entry_list_create();
    const char *data_prefix = MANO_SCRIPT_DATA_PREFIX;
    const size_t data_prefix_size = strlen(data_prefix);
    const char *folder = "scripts/";
    const size_t folder_size = strlen(folder);

    const size_t entry_prefix_size =
        data_prefix_size + folder_size + script_id_size + 1U;

    char *entry_prefix = malloc(entry_prefix_size + 1U);
    bool has_document = false;
    bool ok = entries != NULL && entry_prefix != NULL;

    if (ok) {
        memcpy(entry_prefix, data_prefix, data_prefix_size);
        memcpy(entry_prefix + data_prefix_size, folder, folder_size);

        memcpy(entry_prefix + data_prefix_size + folder_size, script_id,
               script_id_size);

        entry_prefix[entry_prefix_size - 1U] = '/';
        entry_prefix[entry_prefix_size] = '\0';
    }

    for (size_t index = 0; ok && index < relatives.count; ++index) {
        const char *relative = relatives.items[index];
        const size_t relative_size = strlen(relative);

        const mano_text_result_t source = mano_file_join(
            script_root.text, script_root_size, relative, relative_size);

        const mano_bytes_result_t bytes =
            source.status == MANO_OK
                ? mano_file_io_read(source.text, strlen(source.text))
                : (mano_bytes_result_t){MANO_ERR_INVALID, NULL, 0U};

        free(source.text);

        if (bytes.status != MANO_OK) {
            ok = false;
            break;
        }

        if (strcmp(relative, "script.json") == 0) {
            has_document = true;
        }

        const size_t name_size = entry_prefix_size + relative_size;
        char *name = malloc(name_size + 1U);

        if (name == NULL) {
            free(bytes.data);
            ok = false;
            break;
        }

        memcpy(name, entry_prefix, entry_prefix_size);
        memcpy(name + entry_prefix_size, relative, relative_size);
        name[name_size] = '\0';

        ok = mano_pkg_append_bytes(entries, name, name_size, bytes.data,
                                   bytes.size);

        free(name);
        free(bytes.data);
    }

    if (ok && !has_document) {
        // A script never saved carries no stored document yet; the manifest's
        // copy stands in so the import still lands a usable one.
        const size_t name_size = entry_prefix_size + strlen("script.json");
        char *name = malloc(name_size + 1U);

        mano_json_t *stored =
            ok ? mano_script_package_script_to_json(script) : NULL;

        if (name != NULL && stored != NULL) {
            memcpy(name, entry_prefix, entry_prefix_size);

            memcpy(name + entry_prefix_size, "script.json",
                   strlen("script.json") + 1U);

            ok = mano_pkg_append_json(entries, name, name_size, stored);
        } else {
            ok = false;
        }

        free(name);
        mano_json_destroy(stored);
    }

    if (ok) {
        mano_json_t *manifest = mano_json_create_object();
        mano_json_t *script_json = mano_script_package_script_to_json(script);

        if (manifest == NULL || script_json == NULL ||
            mano_json_set(manifest, "version", 7U,
                          mano_json_create_number(
                              MANO_SCRIPT_PACKAGE_VERSION)) != MANO_OK ||
            mano_json_set(manifest, "script", 6U, script_json) != MANO_OK) {
            mano_json_destroy(script_json);
            mano_json_destroy(manifest);
            ok = false;
        } else {
            ok = mano_pkg_append_json(entries, MANO_SCRIPT_MANIFEST_NAME,
                                      strlen(MANO_SCRIPT_MANIFEST_NAME),
                                      manifest);

            mano_json_destroy(manifest);
        }
    }

    free(entry_prefix);
    mano_string_list_destroy(&relatives);
    free(script_root.text);

    if (!ok) {
        mano_archive_entry_list_destroy(entries);

        return mano_script_package_fail(
            mano_i18n_embedded_key_scriptErrorAsset);
    }

    if (mano_file_io_is_content_uri(output_path, output_path_size)) {
        const char *user_dir = mano_store_user_dir(data);
        const char *prefix = ".manotete_uri_write_";
        const size_t prefix_size = strlen(prefix);
        const mano_text_result_t token = mano_file_random_token(16U);
        bool written = false;

        if (token.status == MANO_OK) {
            const size_t name_size = prefix_size + 16U;
            char *name = malloc(name_size + 1U);

            if (name != NULL) {
                memcpy(name, prefix, prefix_size);
                memcpy(name + prefix_size, token.text, 16U);
                name[name_size] = '\0';

                const mano_text_result_t temporary =
                    mano_file_join(user_dir, strlen(user_dir), name, name_size);

                free(name);

                if (temporary.status == MANO_OK) {
                    written = mano_archive_write(temporary.text,
                                                 strlen(temporary.text),
                                                 entries) == MANO_OK;

                    if (written) {
                        const mano_file_path_pair_t pair = {
                            .source = temporary.text,
                            .source_size = strlen(temporary.text),
                            .destination = output_path,
                            .destination_size = output_path_size,
                        };

                        written = mano_file_io_copy_stream(&pair) == MANO_OK;
                    }

                    (void)mano_file_io_remove(temporary.text,
                                              strlen(temporary.text));

                    free(temporary.text);
                }
            }
        }

        free(token.text);
        mano_archive_entry_list_destroy(entries);

        if (!written) {
            return mano_script_package_fail(
                mano_i18n_embedded_key_scriptErrorSave);
        }

        const mano_script_package_result_t result = {true, NULL};

        return result;
    }

    const bool made_parent =
        mano_pkg_ensure_parent(output_path, output_path_size);

    const bool written =
        made_parent &&
        mano_archive_write(output_path, output_path_size, entries) == MANO_OK;

    mano_archive_entry_list_destroy(entries);

    if (!written) {
        return mano_script_package_fail(mano_i18n_embedded_key_scriptErrorSave);
    }

    const mano_script_package_result_t result = {true, NULL};

    return result;
}
