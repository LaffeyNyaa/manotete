#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/package_import_types.h"
#include "manotete/game/data/package_importer_internal.h"
#include "manotete/game/data/package_shared.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

static bool write_bytes(const char *path, size_t path_size,
                        const unsigned char *data, size_t data_size) {
    if (!mano_package_io_ensure_parent(path, path_size)) {
        return false;
    }

    return mano_file_io_write(path, path_size, data, data_size) == MANO_OK;
}

static mano_text_result_t hidden_path(const char *user_dir, const char *prefix,
                                      size_t prefix_size, const char *token) {
    const size_t size = prefix_size + 16U;
    char *name = malloc(size + 1U);

    if (name == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(name, prefix, prefix_size);
    memcpy(name + prefix_size, token, 16U);
    name[size] = '\0';

    const mano_text_result_t result =
        mano_file_join(user_dir, strlen(user_dir), name, size);

    free(name);
    return result;
}

static bool make_commit_dirs(const mano_store_t *data,
                             const mano_package_slot_t *target, const char *id,
                             mano_package_commit_dirs_t *dirs) {
    const mano_text_result_t token = mano_file_random_token(16U);

    if (token.status != MANO_OK) {
        return false;
    }

    const char *user_dir = mano_store_user_dir(data);
    const size_t id_size = strlen(id);
    const size_t destination_size = target->category_size + 1U + id_size;
    char *destination_rel = malloc(destination_size + 1U);

    if (destination_rel == NULL) {
        free(token.text);
        return false;
    }

    memcpy(destination_rel, target->category, target->category_size);
    destination_rel[target->category_size] = '/';
    memcpy(destination_rel + target->category_size + 1U, id, id_size);
    destination_rel[destination_size] = '\0';

    const mano_text_result_t temporary_root =
        hidden_path(user_dir, ".manoteteimport_",
                    sizeof(".manoteteimport_") - 1U, token.text);

    const mano_text_result_t backup_dir =
        hidden_path(user_dir, ".manotetebackup_",
                    sizeof(".manotetebackup_") - 1U, token.text);

    const mano_text_result_t staged_dir =
        temporary_root.status == MANO_OK
            ? mano_file_join(temporary_root.text, strlen(temporary_root.text),
                             destination_rel, destination_size)
            : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    const mano_text_result_t final_dir = mano_file_join(
        user_dir, strlen(user_dir), destination_rel, destination_size);

    const mano_text_result_t category_dir = mano_file_join(
        user_dir, strlen(user_dir), target->category, target->category_size);

    free(token.text);
    free(destination_rel);

    const bool ok =
        temporary_root.status == MANO_OK && backup_dir.status == MANO_OK &&
        staged_dir.status == MANO_OK && final_dir.status == MANO_OK &&
        category_dir.status == MANO_OK;

    if (!ok) {
        free(temporary_root.text);
        free(backup_dir.text);
        free(staged_dir.text);
        free(final_dir.text);
        free(category_dir.text);
        return false;
    }

    *dirs = (mano_package_commit_dirs_t){temporary_root.text, backup_dir.text,
                                         staged_dir.text, final_dir.text,
                                         category_dir.text};

    return true;
}

static bool write_staged(const char *temporary_root,
                         const mano_package_staging_t *plan) {
    if (mano_file_io_make_dir(temporary_root, strlen(temporary_root)) !=
        MANO_OK) {
        return false;
    }

    for (size_t index = 0U; index < plan->count; ++index) {
        const char *relative = plan->items[index].staged;

        const mano_text_result_t path = mano_file_join(
            temporary_root, strlen(temporary_root), relative, strlen(relative));

        if (path.status != MANO_OK ||
            !write_bytes(path.text, strlen(path.text), plan->items[index].data,
                         plan->items[index].size)) {
            free(path.text);
            return false;
        }

        free(path.text);
    }

    return true;
}

static bool commit_import(const mano_package_commit_dirs_t *dirs) {
    bool moved_original = false;
    bool is_directory = false;

    if (mano_file_io_is_directory(dirs->final_dir, strlen(dirs->final_dir),
                                  &is_directory) == MANO_OK &&
        is_directory) {
        const mano_file_path_pair_t pair = {
            dirs->final_dir, strlen(dirs->final_dir), dirs->backup_dir,
            strlen(dirs->backup_dir)};

        moved_original = mano_file_io_rename(&pair) == MANO_OK;

        if (!moved_original) {
            return false;
        }
    }

    is_directory = false;

    const bool category_ready =
        (mano_file_io_is_directory(dirs->category_dir,
                                   strlen(dirs->category_dir),
                                   &is_directory) == MANO_OK &&
         is_directory) ||
        mano_file_io_make_dir(dirs->category_dir, strlen(dirs->category_dir)) ==
            MANO_OK;

    const mano_file_path_pair_t pair = {
        dirs->staged_dir, strlen(dirs->staged_dir), dirs->final_dir,
        strlen(dirs->final_dir)};

    bool committed = category_ready && mano_file_io_rename(&pair) == MANO_OK;

    if (!committed && moved_original) {
        const mano_file_path_pair_t restore = {
            dirs->backup_dir, strlen(dirs->backup_dir), dirs->final_dir,
            strlen(dirs->final_dir)};

        (void)mano_file_io_rename(&restore);
    }

    if (committed && moved_original) {
        (void)mano_file_io_remove_tree_quiet(dirs->backup_dir,
                                             strlen(dirs->backup_dir));
    }

    return committed;
}

void mano_package_import_commit_dirs_destroy(mano_package_commit_dirs_t *dirs) {
    free(dirs->temporary_root);
    free(dirs->backup_dir);
    free(dirs->staged_dir);
    free(dirs->final_dir);
    free(dirs->category_dir);
    *dirs = (mano_package_commit_dirs_t){0};
}

void mano_package_import_staging_destroy(mano_package_staging_t *plan) {
    free(plan->from_root);
    free(plan->to_root);
    free(plan->entity_relative);

    for (size_t index = 0U; index < plan->count; ++index) {
        free(plan->items[index].original);
        free(plan->items[index].staged);
        free(plan->items[index].data);
    }

    free(plan->items);
    *plan = (mano_package_staging_t){0};
}

bool mano_package_import_make_commit_dirs(const mano_store_t *data,
                                          const mano_package_slot_t *target,
                                          const char *id,
                                          mano_package_commit_dirs_t *dirs) {
    return make_commit_dirs(data, target, id, dirs);
}

bool mano_package_import_commit(const mano_package_commit_dirs_t *dirs,
                                const mano_package_staging_t *plan) {
    return write_staged(dirs->temporary_root, plan) && commit_import(dirs);
}
