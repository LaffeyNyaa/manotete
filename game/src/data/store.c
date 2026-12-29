#include "manotete/game/data/store.h"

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
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"

#include "locales_embedded.h"

#define MANO_LIBRARY_TRASH_NAME ".trash"
#define MANO_STALE_STAGING_AGE_SECONDS 3600LL
#define MANO_LIBRARY_SWEEP_DEPTH 3U

static const mano_stale_entry_rule_t STAGING_RULES[] = {
    {".", sizeof(".") - 1U, ".tmp_", sizeof(".tmp_") - 1U, "", 0U, 16U, 0U,
     false, MANO_STALE_STAGING_AGE_SECONDS},
    {".manotetescript_import_", sizeof(".manotetescript_import_") - 1U, "", 0U,
     "", 0U, 16U, 0U, true, MANO_STALE_STAGING_AGE_SECONDS},
    {".manoteteimport_", sizeof(".manoteteimport_") - 1U, "", 0U, "", 0U, 16U,
     0U, true, MANO_STALE_STAGING_AGE_SECONDS},
    {".manotetebackup_", sizeof(".manotetebackup_") - 1U, "", 0U, "", 0U, 16U,
     0U, true, MANO_STALE_STAGING_AGE_SECONDS},
    {".manotete_room_scripts_", sizeof(".manotete_room_scripts_") - 1U, "", 0U,
     "", 0U, 16U, 0U, true, MANO_STALE_STAGING_AGE_SECONDS},
};

struct mano_store {
    char *user_dir;
    mano_character_list_t characters;
    mano_map_list_t maps;
    mano_script_list_t scripts;
    mano_startup_renames_t load_renames;
};

static void startup_renames_clear(mano_startup_renames_t *renames) {
    for (size_t index = 0U; index < renames->characters.count; ++index) {
        mano_id_pair_destroy(&renames->characters.items[index]);
    }

    free(renames->characters.items);
    *renames = (mano_startup_renames_t){0};
}

void mano_store_clear_characters(mano_character_list_t *items) {
    if (items == NULL) {
        return;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        mano_character_destroy(&items->items[index]);
    }

    free(items->items);
    *items = (mano_character_list_t){NULL, 0U, 0U};
}

void mano_store_clear_maps(mano_map_list_t *items) {
    if (items == NULL) {
        return;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        mano_map_destroy(&items->items[index]);
    }

    free(items->items);
    *items = (mano_map_list_t){NULL, 0U, 0U};
}

void mano_store_clear_scripts(mano_script_list_t *items) {
    if (items == NULL) {
        return;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        mano_script_document_destroy(&items->items[index]);
    }

    free(items->items);
    *items = (mano_script_list_t){NULL, 0U, 0U};
}

mano_status_t mano_store_create(const char *user_dir, size_t user_dir_size,
                                mano_store_t **out) {
    if (user_dir == NULL || user_dir_size == 0U || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_store_t *store = calloc(1U, sizeof(*store));

    if (store == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (mano_text_copy(user_dir, user_dir_size, &store->user_dir) != MANO_OK) {
        free(store);
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U;
         index < sizeof(STAGING_RULES) / sizeof(STAGING_RULES[0]); ++index) {
        (void)mano_stale_temp_sweep_sweep_tree(
            store->user_dir, strlen(store->user_dir), &STAGING_RULES[index],
            MANO_LIBRARY_SWEEP_DEPTH);
    }

    const char *categories[] = {"characters", "maps", "scripts"};

    for (size_t index = 0U; index < 3U; ++index) {
        const size_t size = strlen(categories[index]);

        const mano_text_result_t path = mano_file_join(
            store->user_dir, strlen(store->user_dir), categories[index], size);

        if (path.status == MANO_OK) {
            mano_store_sweep_trash(path.text, strlen(path.text));
            free(path.text);
        }
    }

    mano_storage_io_load_characters(store);
    mano_storage_io_load_maps(store);
    mano_storage_io_load_scripts(store);
    store->load_renames = mano_migration_migrate_store(store);
    *out = store;
    return MANO_OK;
}

void mano_store_destroy(mano_store_t *store) {
    if (store == NULL) {
        return;
    }

    free(store->user_dir);
    mano_store_clear_characters(&store->characters);
    mano_store_clear_maps(&store->maps);
    mano_store_clear_scripts(&store->scripts);
    startup_renames_clear(&store->load_renames);
    free(store);
}

const char *mano_store_user_dir(const mano_store_t *store) {
    return store != NULL ? store->user_dir : NULL;
}

mano_character_list_t *mano_store_characters_mut(mano_store_t *store) {
    return store != NULL ? &store->characters : NULL;
}

const mano_character_list_t *mano_store_characters(const mano_store_t *store) {
    return store != NULL ? &store->characters : NULL;
}

mano_character_t *mano_store_character_at(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->characters.count) {
        return NULL;
    }

    return &store->characters.items[index];
}

const mano_character_t *mano_store_character_const_at(const mano_store_t *store,
                                                      size_t index) {
    if (store == NULL || index >= store->characters.count) {
        return NULL;
    }

    return &store->characters.items[index];
}

mano_status_t
mano_store_characters_replace(mano_store_t *store,
                              const mano_character_list_t *source) {
    if (store == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_character_list_t copy = {NULL, 0U, 0U};

    if (source->count != 0U &&
        mano_list_reserve((void **)&copy.items, &copy.capacity, source->count,
                          sizeof(mano_character_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < source->count; ++index) {
        if (mano_character_clone(&source->items[index],
                                 &copy.items[copy.count]) != MANO_OK) {
            mano_store_clear_characters(&copy);
            return MANO_ERR_ALLOC;
        }

        copy.count += 1U;
    }

    mano_store_clear_characters(&store->characters);
    store->characters = copy;
    return MANO_OK;
}

mano_map_list_t *mano_store_maps_mut(mano_store_t *store) {
    return store != NULL ? &store->maps : NULL;
}

const mano_map_list_t *mano_store_maps(const mano_store_t *store) {
    return store != NULL ? &store->maps : NULL;
}

mano_map_t *mano_store_map_at(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->maps.count) {
        return NULL;
    }

    return &store->maps.items[index];
}

const mano_map_t *mano_store_map_const_at(const mano_store_t *store,
                                          size_t index) {
    if (store == NULL || index >= store->maps.count) {
        return NULL;
    }

    return &store->maps.items[index];
}

mano_status_t mano_store_maps_replace(mano_store_t *store,
                                      const mano_map_list_t *source) {
    if (store == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_map_list_t copy = {NULL, 0U, 0U};

    if (source->count != 0U &&
        mano_list_reserve((void **)&copy.items, &copy.capacity, source->count,
                          sizeof(mano_map_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < source->count; ++index) {
        if (mano_map_clone(&source->items[index], &copy.items[copy.count]) !=
            MANO_OK) {
            mano_store_clear_maps(&copy);
            return MANO_ERR_ALLOC;
        }

        copy.count += 1U;
    }

    mano_store_clear_maps(&store->maps);
    store->maps = copy;
    return MANO_OK;
}

mano_script_list_t *mano_store_scripts_mut(mano_store_t *store) {
    return store != NULL ? &store->scripts : NULL;
}

const mano_script_list_t *mano_store_scripts(const mano_store_t *store) {
    return store != NULL ? &store->scripts : NULL;
}

mano_script_document_t *mano_store_script_at(mano_store_t *store,
                                             size_t index) {
    if (store == NULL || index >= store->scripts.count) {
        return NULL;
    }

    return &store->scripts.items[index];
}

const mano_script_document_t *
mano_store_script_const_at(const mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->scripts.count) {
        return NULL;
    }

    return &store->scripts.items[index];
}

mano_status_t mano_store_scripts_replace(mano_store_t *store,
                                         const mano_script_list_t *source) {
    if (store == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_script_list_t copy = {NULL, 0U, 0U};

    if (source->count != 0U &&
        mano_list_reserve((void **)&copy.items, &copy.capacity, source->count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < source->count; ++index) {
        if (mano_script_document_clone(&source->items[index],
                                       &copy.items[copy.count]) != MANO_OK) {
            mano_store_clear_scripts(&copy);
            return MANO_ERR_ALLOC;
        }

        copy.count += 1U;
    }

    mano_store_clear_scripts(&store->scripts);
    store->scripts = copy;
    return MANO_OK;
}

const mano_startup_renames_t *
mano_store_load_renames(const mano_store_t *store) {
    return store != NULL ? &store->load_renames : NULL;
}
