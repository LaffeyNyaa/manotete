#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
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
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/migration.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/stale_temp_sweep.h"
#include "manotete/game/data/storage.h"
#include "manotete/game/data/storage_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"

#include "locales_embedded.h"

#define MANO_LIBRARY_TRASH_NAME ".trash"
#define MANO_LIBRARY_SWEEP_DEPTH 3U

struct mano_store {
    char *user_dir;
    mano_character_list_t characters;
    mano_map_list_t maps;
    mano_script_list_t scripts;
    mano_startup_renames_t load_renames;
};

typedef struct mano_name_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_name_list_t;

static bool collect_entry_name(const char *name, size_t name_size,
                               bool is_directory, void *user) {
    (void)is_directory;
    mano_name_list_t *list = user;
    char *copy = NULL;

    if (mano_text_copy(name, name_size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&list->items, &list->capacity,
                          list->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    list->items[list->count] = copy;
    list->count += 1U;
    return true;
}

static void name_list_clear(mano_name_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    *list = (mano_name_list_t){NULL, 0U, 0U};
}

void mano_store_sweep_trash(const char *root, size_t root_size) {
    const mano_text_result_t trash =
        mano_file_join(root, root_size, MANO_LIBRARY_TRASH_NAME,
                       sizeof(MANO_LIBRARY_TRASH_NAME) - 1U);

    bool is_directory = false;

    if (trash.status != MANO_OK ||
        mano_file_io_is_directory(trash.text, strlen(trash.text),
                                  &is_directory) != MANO_OK ||
        !is_directory) {
        free(trash.text);
        return;
    }

    mano_name_list_t names = {NULL, 0U, 0U};

    (void)mano_file_io_entries(trash.text, strlen(trash.text), "", 0U,
                               MANO_FILE_ENTRY_FILTER_ALL, collect_entry_name,
                               &names);

    for (size_t index = 0U; index < names.count; ++index) {
        const mano_text_result_t path =
            mano_file_join(trash.text, strlen(trash.text), names.items[index],
                           strlen(names.items[index]));

        if (path.status == MANO_OK) {
            bool entry_is_dir = false;

            if (mano_file_io_is_directory(path.text, strlen(path.text),
                                          &entry_is_dir) == MANO_OK &&
                entry_is_dir) {
                (void)mano_file_io_remove_tree_quiet(path.text,
                                                     strlen(path.text));
            } else {
                (void)mano_file_io_remove_quiet(path.text, strlen(path.text));
            }

            free(path.text);
        }
    }

    name_list_clear(&names);
    free(trash.text);
}

bool mano_store_discard_folder(const mano_store_t *store, const char *relative,
                               size_t relative_size) {
    const mano_text_result_t directory =
        mano_store_path(store, relative, relative_size);

    bool is_directory = false;

    if (directory.status != MANO_OK || directory.text == NULL ||
        mano_file_io_is_directory(directory.text, strlen(directory.text),
                                  &is_directory) != MANO_OK) {
        free(directory.text);
        return false;
    }

    if (!is_directory) {
        free(directory.text);
        return true;
    }

    // The trash sits beside the library folder, one level under the category
    // root, so moving into it never crosses a filesystem boundary.
    const char *user_dir = mano_store_user_dir(store);
    const char *slash = memchr(relative, '/', relative_size);

    const size_t category_size =
        slash != NULL ? (size_t)(slash - relative) : 0U;

    const mano_text_result_t category =
        mano_file_join(user_dir, strlen(user_dir), relative, category_size);

    const mano_text_result_t trash = mano_file_join(
        category.text, strlen(category.text), MANO_LIBRARY_TRASH_NAME,
        sizeof(MANO_LIBRARY_TRASH_NAME) - 1U);

    free(category.text);

    bool trash_ready = mano_file_io_is_directory(trash.text, strlen(trash.text),
                                                 &is_directory) == MANO_OK &&
                       is_directory;

    if (!trash_ready) {
        trash_ready =
            mano_file_io_make_dir(trash.text, strlen(trash.text)) == MANO_OK;
    }

    const mano_text_result_t token = mano_file_random_token(8U);
    const char *folder_name = relative + category_size + 1U;
    const size_t folder_name_size = relative_size - category_size - 1U;
    mano_text_builder_t builder;
    mano_text_builder_init(&builder);

    mano_status_t status = MANO_OK;

    if (!trash_ready || token.status != MANO_OK) {
        status = MANO_ERR_IO;
    }

    if (status == MANO_OK) {
        status = mano_text_builder_append_cstr(&builder, trash.text);
    }

    if (status == MANO_OK) {
        status = mano_text_builder_push(&builder, '/');
    }

    if (status == MANO_OK) {
        status = mano_text_builder_append_cstr(&builder, token.text);
    }

    if (status == MANO_OK) {
        status = mano_text_builder_push(&builder, '.');
    }

    if (status == MANO_OK) {
        status =
            mano_text_builder_append(&builder, folder_name, folder_name_size);
    }

    const mano_text_result_t staged = status == MANO_OK
                                          ? mano_text_builder_finish(&builder)
                                          : (mano_text_result_t){status, NULL};

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
    }

    free(token.text);
    free(trash.text);

    bool moved = false;

    if (staged.status == MANO_OK) {
        const mano_file_path_pair_t pair = {directory.text,
                                            strlen(directory.text), staged.text,
                                            strlen(staged.text)};

        moved = mano_file_io_rename(&pair) == MANO_OK;

        if (moved) {
            // Leftover bytes of a still-held file wait in the trash for a later
            // sweep; they are invisible to the library.
            (void)mano_file_io_remove_tree_quiet(staged.text,
                                                 strlen(staged.text));
        }

        free(staged.text);
    }

    free(directory.text);
    return moved;
}

bool mano_store_character_delete(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->characters.count) {
        return false;
    }

    const char *id = store->characters.items[index].id;
    const size_t id_size = id != NULL ? strlen(id) : 0U;
    char *relative = malloc(sizeof("characters/") + id_size + 1U);

    if (relative == NULL) {
        return false;
    }

    memcpy(relative, "characters/", sizeof("characters/") - 1U);
    memcpy(relative + sizeof("characters/") - 1U, id, id_size);
    relative[sizeof("characters/") - 1U + id_size] = '\0';

    const bool discarded = mano_store_discard_folder(
        store, relative, sizeof("characters/") + id_size - 1U);

    free(relative);

    if (!discarded) {
        return false;
    }

    mano_character_destroy(&store->characters.items[index]);

    mano_list_remove_at(store->characters.items, &store->characters.count,
                        index, sizeof(mano_character_t));

    return true;
}

bool mano_store_script_delete(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->scripts.count) {
        return false;
    }

    const char *id = store->scripts.items[index].id;
    const size_t id_size = id != NULL ? strlen(id) : 0U;
    char *relative = malloc(sizeof("scripts/") + id_size + 1U);

    if (relative == NULL) {
        return false;
    }

    memcpy(relative, "scripts/", sizeof("scripts/") - 1U);
    memcpy(relative + sizeof("scripts/") - 1U, id, id_size);
    relative[sizeof("scripts/") - 1U + id_size] = '\0';

    const bool discarded = mano_store_discard_folder(
        store, relative, sizeof("scripts/") + id_size - 1U);

    free(relative);

    if (!discarded) {
        return false;
    }

    mano_script_document_destroy(&store->scripts.items[index]);

    mano_list_remove_at(store->scripts.items, &store->scripts.count, index,
                        sizeof(mano_script_document_t));

    return true;
}

mano_text_result_t mano_store_path(const mano_store_t *store,
                                   const char *relative, size_t relative_size) {
    if (store == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    if (relative_size == 0U ||
        !mano_archive_safe_relative(relative, relative_size)) {
        char *empty = NULL;
        (void)mano_text_copy("", 0U, &empty);
        return (mano_text_result_t){MANO_OK, empty};
    }

    return mano_file_join(store->user_dir, strlen(store->user_dir), relative,
                          relative_size);
}

static mano_text_result_t category_dir(const mano_store_t *store,
                                       const char *category,
                                       size_t category_size, const char *id) {
    const size_t id_size = id != NULL ? strlen(id) : 0U;
    const size_t relative_size = category_size + 1U + id_size;
    char *relative = malloc(relative_size + 1U);

    if (relative == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(relative, category, category_size);
    relative[category_size] = '/';
    memcpy(relative + category_size + 1U, id, id_size);
    relative[relative_size] = '\0';

    const mano_text_result_t result =
        mano_store_path(store, relative, relative_size);

    free(relative);
    return result;
}

mano_text_result_t mano_store_character_dir(const mano_store_t *store,
                                            const mano_character_t *character) {
    if (store == NULL || character == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return category_dir(store, "characters", sizeof("characters") - 1U,
                        character->id);
}

mano_text_result_t mano_store_map_dir(const mano_store_t *store,
                                      const mano_map_t *map_data) {
    if (store == NULL || map_data == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return category_dir(store, "maps", sizeof("maps") - 1U, map_data->id);
}

mano_text_result_t mano_store_script_dir(const mano_store_t *store,
                                         const mano_script_document_t *script) {
    if (store == NULL || script == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    return category_dir(store, "scripts", sizeof("scripts") - 1U, script->id);
}
