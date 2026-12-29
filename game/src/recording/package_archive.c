#include "manotete/game/recording/package_archive.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/temp_directory.h"

#define MANO_PACKAGE_MANIFEST_LIMIT (1U << 20U)
#define MANO_PACKAGE_MAX_BYTES (512ULL * 1024ULL * 1024ULL)

static bool safe_entry_name(const char *name, size_t size) {
    if (size == 0U || (size == 1U && name[0] == '.') ||
        (size == 2U && name[0] == '.' && name[1] == '.')) {
        return false;
    }

    for (size_t index = 0; index < size; ++index) {
        char value = name[index];

        if (value == '/' || value == '\\' || value == ':' || value == '\0') {
            return false;
        }
    }

    return true;
}

static bool ascii_fold_equals(const char *left, size_t left_size,
                              const char *right, size_t right_size) {
    if (left_size != right_size) {
        return false;
    }

    for (size_t index = 0; index < left_size; ++index) {
        if (mano_utf8_ascii_lower(left[index]) !=
            mano_utf8_ascii_lower(right[index])) {
            return false;
        }
    }

    return true;
}

static bool duplicate_entry_names(const mano_archive_entry_list_t *entries) {
    size_t count = mano_archive_entry_list_count(entries);

    for (size_t index = 0; index < count; ++index) {
        const mano_archive_entry_t *left =
            mano_archive_entry_list_at(entries, index);

        size_t left_size = left->name_size;

        if (left_size != 0U && left->name[left_size - 1U] == '/') {
            --left_size;
        }

        for (size_t other = index + 1U; other < count; ++other) {
            const mano_archive_entry_t *right =
                mano_archive_entry_list_at(entries, other);

            size_t right_size = right->name_size;

            if (right_size != 0U && right->name[right_size - 1U] == '/') {
                --right_size;
            }

            if (ascii_fold_equals(left->name, left_size, right->name,
                                  right_size)) {
                return true;
            }
        }
    }

    return false;
}

mano_text_result_t mano_package_archive_temporary_path(const char *prefix,
                                                       size_t prefix_size) {
    mano_text_result_t dir = mano_paths_pref_directory();

    if (dir.status != MANO_OK) {
        return dir;
    }

    mano_text_result_t base =
        mano_file_join(dir.text, strlen(dir.text), prefix, prefix_size);

    free(dir.text);

    if (base.status != MANO_OK) {
        return base;
    }

    mano_text_result_t temporary =
        mano_file_temp_path(base.text, strlen(base.text));

    free(base.text);
    return temporary;
}

bool mano_package_archive_add_file_entry(mano_archive_entry_list_t *entries,
                                         const char *name, size_t name_size,
                                         const char *path, size_t path_size) {
    if (entries == NULL || name == NULL || path == NULL) {
        return false;
    }

    mano_bytes_result_t bytes = mano_file_io_read(path, path_size);

    if (bytes.status != MANO_OK) {
        return false;
    }

    mano_status_t status = mano_archive_entry_list_append(
        entries, name, name_size, bytes.data, bytes.size, NULL);

    free(bytes.data);
    return status == MANO_OK;
}

bool mano_package_archive_parse_import_manifest(const char *text, size_t size,
                                                char **name) {
    if (text == NULL || name == NULL) {
        return false;
    }

    mano_json_t *root = NULL;

    bool ok = mano_json_parse(text, size, &root) == MANO_OK &&
              root->kind == MANO_JSON_OBJECT;

    if (ok) {
        const mano_json_t *version = mano_json_get(
            root, "format_version", sizeof("format_version") - 1U);

        const mano_json_t *recording =
            mano_json_get(root, "name", sizeof("name") - 1U);

        ok = version != NULL && version->kind == MANO_JSON_NUMBER &&
             mano_format_version_supported((int)version->value.number) &&
             recording != NULL && recording->kind == MANO_JSON_STRING;
    }

    if (ok) {
        const mano_json_t *recording =
            mano_json_get(root, "name", sizeof("name") - 1U);

        *name = malloc(recording->text_size + 1U);

        if (*name == NULL) {
            ok = false;
        } else {
            memcpy(*name, recording->text, recording->text_size);
            (*name)[recording->text_size] = '\0';
        }
    }

    mano_json_destroy(root);
    return ok;
}

typedef struct dir_entry {
    char *name;
    bool is_directory;
} dir_entry_t;

typedef struct dir_entry_list {
    dir_entry_t *items;
    size_t count;
    size_t capacity;
} dir_entry_list_t;

static void dir_entry_list_destroy(dir_entry_list_t *list) {
    for (size_t index = 0; index < list->count; ++index) {
        free(list->items[index].name);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool dir_entry_visitor(const char *name, size_t name_size,
                              bool is_directory, void *user) {
    dir_entry_list_t *list = (dir_entry_list_t *)user;

    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 16U : list->capacity * 2U;
        dir_entry_t *items = realloc(list->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = next;
    }

    mano_text_result_t owned = mano_recording_text_copy(name, name_size);

    if (owned.status != MANO_OK) {
        return false;
    }

    list->items[list->count++] = (dir_entry_t){owned.text, is_directory};
    return true;
}

static bool add_directory_entries(mano_archive_entry_list_t *entries,
                                  const char *directory, size_t directory_size,
                                  const char *base, size_t base_size) {
    dir_entry_list_t children = {0};

    bool ok = mano_file_io_entries(directory, directory_size, "", 0U,
                                   MANO_FILE_ENTRY_FILTER_ALL,
                                   dir_entry_visitor, &children) == MANO_OK;

    for (size_t index = 0; ok && index < children.count; ++index) {
        const dir_entry_t *child = &children.items[index];
        size_t name_size = strlen(child->name);

        size_t rel_size = directory_size - base_size;
        char *rel = malloc(rel_size + name_size + 2U);

        if (rel == NULL) {
            ok = false;
            break;
        }

        size_t offset = 0U;

        if (rel_size != 0U) {
            memcpy(rel, directory + base_size, rel_size);
            offset = rel_size;
        }

        memcpy(rel + offset, child->name, name_size);
        offset += name_size;

        if (child->is_directory) {
            rel[offset++] = '/';
            rel[offset] = '\0';

            ok = mano_archive_entry_list_append(entries, rel, offset, NULL, 0U,
                                                NULL) == MANO_OK;

            free(rel);

            if (!ok) {
                break;
            }

            mano_text_result_t path = mano_file_join(directory, directory_size,
                                                     child->name, name_size);

            if (path.status != MANO_OK) {
                ok = false;
                break;
            }

            ok = add_directory_entries(entries, path.text, strlen(path.text),
                                       base, base_size);

            free(path.text);
        } else {
            rel[offset] = '\0';

            mano_text_result_t path = mano_file_join(directory, directory_size,
                                                     child->name, name_size);

            ok = path.status == MANO_OK &&
                 mano_package_archive_add_file_entry(
                     entries, rel, offset, path.text, strlen(path.text));

            free(rel);
            free(path.text);
        }
    }

    dir_entry_list_destroy(&children);
    return ok;
}

bool mano_package_archive_add_directory_entries(
    mano_archive_entry_list_t *entries, const char *directory,
    size_t directory_size, const char *base, size_t base_size) {
    return add_directory_entries(entries, directory, directory_size, base,
                                 base_size);
}

void mano_package_entry_result_destroy(mano_package_entry_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->recording);
    free(result->error);
    result->recording = NULL;
    result->error = NULL;
}

void mano_package_extract_result_destroy(
    mano_package_extract_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->target);
    free(result->error);
    result->target = NULL;
    result->error = NULL;
}

bool mano_package_archive_read_import_entries(
    const char *source, size_t source_size, mano_temp_file_t *temporary,
    mano_archive_entry_list_t **entries, mano_package_entry_result_t *result) {
    if (result == NULL || entries == NULL) {
        return false;
    }

    *entries = NULL;
    free(result->recording);
    free(result->error);
    result->recording = NULL;
    result->error = NULL;

    if (source == NULL || source_size == 0U) {
        return mano_recording_text_fail(&result->error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    char *local = NULL;
    bool ok = true;

    if (mano_file_io_is_content_uri(source, source_size)) {
        mano_text_result_t staged = mano_package_archive_temporary_path(
            ".manotete_uri_import_", sizeof(".manotete_uri_import_") - 1U);

        ok = staged.status == MANO_OK &&
             mano_temp_file_set(temporary, staged.text, strlen(staged.text)) ==
                 MANO_OK;

        free(staged.text);

        if (ok) {
            const char *path = mano_temp_file_path(temporary);

            mano_file_path_pair_t pair = {source, source_size, path,
                                          strlen(path)};

            ok = mano_file_io_copy(&pair) == MANO_OK;
        }

        if (ok) {
            const char *path = mano_temp_file_path(temporary);

            mano_text_result_t copy =
                mano_recording_text_copy(path, strlen(path));

            local = copy.text;
            ok = copy.status == MANO_OK;
        }
    } else {
        local = malloc(source_size + 1U);

        if (local != NULL) {
            memcpy(local, source, source_size);
            local[source_size] = '\0';
        } else {
            ok = false;
        }
    }

    if (!ok) {
        free(local);

        return mano_recording_text_fail(&result->error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    uint64_t size = 0U;

    if (mano_file_io_size(local, strlen(local), &size) != MANO_OK) {
        free(local);

        return mano_recording_text_fail(&result->error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    if (size > MANO_PACKAGE_MAX_BYTES) {
        free(local);

        return mano_recording_text_fail(&result->error, "packageErrorImport",
                                        sizeof("packageErrorImport") - 1U);
    }

    mano_archive_entry_list_t *list = NULL;
    ok = mano_archive_read(local, strlen(local), &list) == MANO_OK;

    free(local);

    if (!ok) {
        return mano_recording_text_fail(&result->error, "packageErrorOpen",
                                        sizeof("packageErrorOpen") - 1U);
    }

    if (duplicate_entry_names(list)) {
        mano_archive_entry_list_destroy(list);

        return mano_recording_text_fail(&result->error, "packageErrorFormat",
                                        sizeof("packageErrorFormat") - 1U);
    }

    const mano_archive_entry_t *manifest = NULL;
    size_t count = mano_archive_entry_list_count(list);

    for (size_t index = 0; index < count; ++index) {
        const mano_archive_entry_t *item =
            mano_archive_entry_list_at(list, index);

        if (item->name_size == sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U &&
            memcmp(item->name, MANO_RECORDING_MANIFEST_NAME, item->name_size) ==
                0) {
            manifest = item;
            break;
        }
    }

    if (manifest == NULL || manifest->data_size > MANO_PACKAGE_MANIFEST_LIMIT) {
        mano_archive_entry_list_destroy(list);

        return mano_recording_text_fail(&result->error, "packageErrorFormat",
                                        sizeof("packageErrorFormat") - 1U);
    }

    char *text = malloc(manifest->data_size + 1U);

    if (text == NULL) {
        mano_archive_entry_list_destroy(list);

        return mano_recording_text_fail(&result->error, "packageErrorFormat",
                                        sizeof("packageErrorFormat") - 1U);
    }

    if (manifest->data_size != 0U) {
        memcpy(text, manifest->data, manifest->data_size);
    }

    text[manifest->data_size] = '\0';

    ok = mano_package_archive_parse_import_manifest(text, manifest->data_size,
                                                    &result->recording);

    free(text);

    if (!ok || !safe_entry_name(result->recording, strlen(result->recording)) ||
        !mano_archive_safe_relative(result->recording,
                                    strlen(result->recording))) {
        free(result->recording);
        result->recording = NULL;
        mano_archive_entry_list_destroy(list);

        return mano_recording_text_fail(&result->error, "packageErrorFormat",
                                        sizeof("packageErrorFormat") - 1U);
    }

    *entries = list;
    return true;
}

static bool valid_archive_name(const char *name, size_t size) {
    if (size == 0U) {
        return false;
    }

    for (size_t index = 0; index < size; ++index) {
        if (name[index] == '\\' || name[index] == '\0') {
            return false;
        }
    }

    return mano_archive_safe_relative(name, size);
}

static bool extract_file(const mano_archive_entry_t *item, const char *target,
                         size_t target_size) {
    mano_text_result_t parent = mano_file_parent_path(target, target_size);

    if (parent.status == MANO_OK && parent.text[0] != '\0') {
        mano_file_io_make_dir(parent.text, strlen(parent.text));
        free(parent.text);
    } else {
        free(parent.text);
    }

    return mano_file_io_write(target, target_size, item->data,
                              item->data_size) == MANO_OK;
}

static bool extract_entries(const mano_archive_entry_list_t *entries,
                            const char *directory, size_t directory_size,
                            char **error) {
    bool manifest_seen = false;
    size_t count = mano_archive_entry_list_count(entries);

    for (size_t index = 0; index < count; ++index) {
        const mano_archive_entry_t *item =
            mano_archive_entry_list_at(entries, index);

        size_t size = item->name_size;
        bool is_directory = size != 0U && item->name[size - 1U] == '/';

        if (is_directory) {
            --size;
        }

        if (!valid_archive_name(item->name, size)) {
            return mano_recording_text_fail(error, "packageErrorFormat",
                                            sizeof("packageErrorFormat") - 1U);
        }

        mano_text_result_t target =
            mano_file_join(directory, directory_size, item->name, size);

        if (target.status != MANO_OK) {
            return mano_recording_text_fail(error, "packageErrorImport",
                                            sizeof("packageErrorImport") - 1U);
        }

        bool ok = true;

        if (is_directory) {
            ok = mano_file_io_make_dir(target.text, strlen(target.text)) ==
                 MANO_OK;
        } else {
            if (size == sizeof(MANO_RECORDING_MANIFEST_NAME) - 1U &&
                memcmp(item->name, MANO_RECORDING_MANIFEST_NAME, size) == 0) {
                if (item->data_size > MANO_PACKAGE_MANIFEST_LIMIT) {
                    ok = false;
                } else {
                    manifest_seen = true;
                }
            }

            if (ok) {
                ok = extract_file(item, target.text, strlen(target.text));
            }
        }

        free(target.text);

        if (!ok) {
            return mano_recording_text_fail(
                error,
                is_directory ? "packageErrorImport" : "packageErrorFormat",
                is_directory ? sizeof("packageErrorImport") - 1U
                             : sizeof("packageErrorFormat") - 1U);
        }
    }

    if (!manifest_seen) {
        return mano_recording_text_fail(error, "packageErrorFormat",
                                        sizeof("packageErrorFormat") - 1U);
    }

    return true;
}

bool mano_package_archive_extract_import(
    const char *root, size_t root_size, const char *recording,
    size_t recording_size, const mano_archive_entry_list_t *entries,
    mano_package_extract_result_t *result) {
    if (result == NULL || root == NULL || recording == NULL ||
        entries == NULL) {
        return false;
    }

    free(result->target);
    free(result->error);
    result->target = NULL;
    result->error = NULL;

    if (mano_file_io_make_dir(root, root_size) != MANO_OK) {
        return mano_recording_text_fail(&result->error, "packageErrorImport",
                                        sizeof("packageErrorImport") - 1U);
    }

    mano_text_result_t unique = mano_claim_recording_directory(
        root, root_size, recording, recording_size);

    if (unique.status != MANO_OK || unique.text == NULL) {
        free(unique.text);

        return mano_recording_text_fail(&result->error, "packageErrorImport",
                                        sizeof("packageErrorImport") - 1U);
    }

    result->target =
        mano_file_join(root, root_size, unique.text, strlen(unique.text)).text;

    free(unique.text);

    if (result->target == NULL) {
        return mano_recording_text_fail(&result->error, "packageErrorImport",
                                        sizeof("packageErrorImport") - 1U);
    }

    mano_text_result_t staging =
        mano_file_temp_path(result->target, strlen(result->target));

    if (staging.status != MANO_OK ||
        mano_file_io_make_dir(staging.text, strlen(staging.text)) != MANO_OK) {
        free(staging.text);

        return mano_recording_text_fail(&result->error, "packageErrorImport",
                                        sizeof("packageErrorImport") - 1U);
    }

    mano_temp_directory_t *staged =
        mano_temp_directory_create(staging.text, strlen(staging.text));

    free(staging.text);

    bool ok = false;

    if (staged != NULL) {
        const char *staged_path = mano_temp_directory_path(staged);
        char *extract_error = NULL;

        ok = extract_entries(entries, staged_path, strlen(staged_path),
                             &extract_error);

        if (ok) {
            mano_file_io_remove_tree_quiet(result->target,
                                           strlen(result->target));

            mano_file_path_pair_t pair = {staged_path, strlen(staged_path),
                                          result->target,
                                          strlen(result->target)};

            ok = mano_file_io_rename(&pair) == MANO_OK;
        }

        if (ok) {
            mano_temp_directory_release(staged);
        } else if (extract_error != NULL) {
            free(result->error);
            result->error = extract_error;
        } else {
            mano_recording_text_fail(&result->error, "packageErrorImport",
                                     sizeof("packageErrorImport") - 1U);
        }

        mano_temp_directory_destroy(staged);
    }

    return ok;
}
