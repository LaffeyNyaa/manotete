#include "manotete/game/data/package_shared.h"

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
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static const char *localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();
    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

char *mano_package_io_fail(const char *key) {
    const char *text = localized(key);
    char *copy = NULL;

    if (text == NULL) {
        return NULL;
    }

    if (mano_text_copy(text, strlen(text), &copy) != MANO_OK) {
        return NULL;
    }

    return copy;
}

char *mano_package_io_fail_named(const char *key, const char *name,
                                 size_t name_size) {
    const mano_locale_t *locale = mano_locale_instance();

    if (locale == NULL) {
        return NULL;
    }

    char *buffer = NULL;

    if (mano_text_copy(name, name_size, &buffer) != MANO_OK) {
        return NULL;
    }

    const mano_text_result_t rendered = mano_locale_format(locale, key, buffer);
    free(buffer);
    return rendered.status == MANO_OK ? rendered.text : NULL;
}

bool mano_package_io_ensure_parent(const char *file_path,
                                   size_t file_path_size) {
    const mano_text_result_t parent =
        mano_file_parent_path(file_path, file_path_size);

    if (parent.status != MANO_OK) {
        return false;
    }

    const bool ok =
        parent.text[0] == '\0' ||
        mano_file_io_make_dir(parent.text, strlen(parent.text)) == MANO_OK;

    free(parent.text);
    return ok;
}

mano_text_result_t mano_package_io_temporary_path(const char *prefix,
                                                  size_t prefix_size) {
    const mano_text_result_t directory = mano_paths_pref_directory();

    if (directory.status != MANO_OK) {
        return directory;
    }

    const mano_text_result_t token = mano_file_random_token(16U);

    if (token.status != MANO_OK) {
        free(directory.text);
        return token;
    }

    const size_t directory_size = strlen(directory.text);
    char *path = malloc(directory_size + prefix_size + 16U + 1U);

    if (path == NULL) {
        free(directory.text);
        free(token.text);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(path, directory.text, directory_size);
    memcpy(path + directory_size, prefix, prefix_size);
    memcpy(path + directory_size + prefix_size, token.text, 16U);
    path[directory_size + prefix_size + 16U] = '\0';
    free(directory.text);
    free(token.text);
    return (mano_text_result_t){MANO_OK, path};
}

bool mano_package_io_is_entity_asset(const char *relative, size_t relative_size,
                                     const char *root, size_t root_size) {
    if (relative == NULL || root == NULL || relative_size <= root_size ||
        !mano_archive_safe_relative(relative, relative_size)) {
        return false;
    }

    return memcmp(relative, root, root_size) == 0;
}

static char *validate_manifest(const mano_json_t *manifest,
                               mano_package_info_t *info) {
    if (manifest == NULL || manifest->kind != MANO_JSON_OBJECT) {
        return mano_package_io_fail(mano_i18n_embedded_key_packageErrorFormat);
    }

    int64_t version = 0;
    char *kind = NULL;
    char *id = NULL;
    char *name = NULL;

    const mano_json_t *assets =
        mano_json_get(manifest, MANO_JSON_FIELD("assets"));

    bool ok = true;

    if (!mano_json_fields_read_integer(manifest, MANO_JSON_FIELD("version"),
                                       &version) ||
        version != (int64_t)MANO_PACKAGE_VERSION ||
        !mano_json_fields_read_string(manifest, MANO_JSON_FIELD("kind"),
                                      &kind) ||
        !mano_json_fields_read_string(manifest, MANO_JSON_FIELD("id"), &id) ||
        !mano_json_fields_read_string(manifest, MANO_JSON_FIELD("name"),
                                      &name) ||
        assets == NULL || assets->kind != MANO_JSON_ARRAY) {
        ok = false;
    }

    if (ok) {
        for (const mano_json_t *node = assets->child; node != NULL;
             node = node->next) {
            if (node->kind != MANO_JSON_STRING) {
                ok = false;
                break;
            }
        }
    }

    if (ok && kind != NULL) {
        if (strcmp(kind, "map") == 0) {
            info->kind = MANO_PACKAGE_KIND_MAP;
        } else if (strcmp(kind, "character") == 0) {
            info->kind = MANO_PACKAGE_KIND_CHARACTER;
        } else {
            ok = false;
        }
    } else if (ok) {
        ok = false;
    }

    if (ok &&
        (id == NULL || id[0] == '\0' || !mano_name_usable(id, strlen(id)))) {
        ok = false;
    }

    char *destination = NULL;
    char *named_error = NULL;

    if (ok) {
        const mano_text_result_t trimmed =
            mano_name_trim(name, name != NULL ? strlen(name) : 0U);

        if (trimmed.status != MANO_OK || trimmed.text[0] == '\0') {
            ok = false;
        } else if (!mano_name_usable(trimmed.text, strlen(trimmed.text))) {
            named_error = mano_package_io_fail_named(
                mano_i18n_embedded_key_packageErrorName, trimmed.text,
                strlen(trimmed.text));

            ok = false;
        } else {
            destination = trimmed.text;
        }

        if (destination == NULL) {
            free(trimmed.text);
        }
    }

    if (ok) {
        info->source_id = id;
        info->id = destination;
        info->name = NULL;

        if (mano_text_clone(destination, &info->name) != MANO_OK) {
            mano_package_info_destroy(info);
            ok = false;
        }
    }

    free(kind);
    free(id);
    free(name);

    if (named_error != NULL) {
        return named_error;
    }

    return ok ? NULL
              : mano_package_io_fail(mano_i18n_embedded_key_packageErrorFormat);
}

char *mano_package_io_load_package(const char *package_path,
                                   size_t package_path_size,
                                   mano_archive_entry_list_t **entries,
                                   mano_json_t **manifest,
                                   mano_package_info_t *info) {
    if (package_path == NULL || entries == NULL || manifest == NULL ||
        info == NULL) {
        return NULL;
    }

    *entries = NULL;
    *manifest = NULL;
    *info = (mano_package_info_t){0};

    char *local = NULL;
    char *temporary = NULL;

    if (mano_file_io_is_content_uri(package_path, package_path_size)) {
        const mano_text_result_t staged = mano_package_io_temporary_path(
            ".manotete_uri_read_", sizeof(".manotete_uri_read_") - 1U);

        if (staged.status != MANO_OK) {
            return mano_package_io_fail(
                mano_i18n_embedded_key_packageErrorOpen);
        }

        temporary = staged.text;

        const mano_file_path_pair_t pair = {package_path, package_path_size,
                                            temporary, strlen(temporary)};

        if (mano_file_io_copy(&pair) != MANO_OK) {
            (void)mano_file_io_remove_quiet(temporary, strlen(temporary));
            free(temporary);

            return mano_package_io_fail(
                mano_i18n_embedded_key_packageErrorOpen);
        }

        local = temporary;
    } else {
        local = (char *)package_path;
    }

    const mano_status_t status =
        mano_archive_read(local, strlen(local), entries);

    free(temporary);

    if (status != MANO_OK) {
        return mano_package_io_fail(mano_i18n_embedded_key_packageErrorOpen);
    }

    const mano_archive_entry_t *manifest_entry = NULL;

    for (size_t index = 0U; index < mano_archive_entry_list_count(*entries);
         ++index) {
        const mano_archive_entry_t *candidate =
            mano_archive_entry_list_at(*entries, index);

        if (candidate != NULL &&
            strcmp(candidate->name, MANO_PACKAGE_MANIFEST_NAME) == 0) {
            manifest_entry = candidate;
            break;
        }
    }

    if (manifest_entry == NULL) {
        mano_archive_entry_list_destroy(*entries);
        *entries = NULL;
        return mano_package_io_fail(mano_i18n_embedded_key_packageErrorFormat);
    }

    if (mano_json_parse((const char *)manifest_entry->data,
                        manifest_entry->data_size, manifest) != MANO_OK) {
        mano_archive_entry_list_destroy(*entries);
        *entries = NULL;
        return mano_package_io_fail(mano_i18n_embedded_key_packageErrorFormat);
    }

    char *error = validate_manifest(*manifest, info);

    if (error != NULL) {
        mano_json_destroy(*manifest);
        *manifest = NULL;
        mano_archive_entry_list_destroy(*entries);
        *entries = NULL;
        return error;
    }

    return NULL;
}
