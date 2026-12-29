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

static const char *localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();
    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

static mano_text_result_t free_name(const char *const *names, size_t count,
                                    const char *base, size_t base_size) {
    const mano_text_result_t folded_base = mano_name_folded(base, base_size);

    if (folded_base.status != MANO_OK) {
        return folded_base;
    }

    bool taken = false;

    for (size_t index = 0U; index < count; ++index) {
        const char *name = names[index];

        const mano_text_result_t folded =
            mano_name_folded(name, name != NULL ? strlen(name) : 0U);

        if (folded.status == MANO_OK &&
            strcmp(folded.text, folded_base.text) == 0) {
            taken = true;
            free(folded.text);
            break;
        }

        free(folded.text);
    }

    if (!taken) {
        free(folded_base.text);
        char *copy = NULL;
        const mano_status_t status = mano_text_copy(base, base_size, &copy);
        return (mano_text_result_t){status, copy};
    }

    char suffix[32];
    char *candidate = NULL;
    size_t candidate_size = 0U;

    for (size_t number = 2U;; ++number) {
        const int written = snprintf(suffix, sizeof(suffix), " %zu", number);

        if (written <= 0 || (size_t)written >= sizeof(suffix)) {
            free(folded_base.text);
            return (mano_text_result_t){MANO_ERR_RANGE, NULL};
        }

        const mano_text_result_t fitted =
            mano_name_fit(base, base_size, (size_t)written);

        if (fitted.status != MANO_OK) {
            free(folded_base.text);
            return fitted;
        }

        const size_t length = strlen(fitted.text);

        const bool trailing_bad =
            length != 0U && (fitted.text[length - 1U] == '.' ||
                             fitted.text[length - 1U] == ' ');

        const size_t effective = trailing_bad ? length - 1U : length;
        candidate_size = effective + (size_t)written;
        free(candidate);
        candidate = malloc(candidate_size + 1U);

        if (candidate == NULL) {
            free(fitted.text);
            free(folded_base.text);
            return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
        }

        memcpy(candidate, fitted.text, effective);
        memcpy(candidate + effective, suffix, (size_t)written);
        candidate[candidate_size] = '\0';
        free(fitted.text);

        const mano_text_result_t folded =
            mano_name_folded(candidate, candidate_size);

        taken = false;

        if (folded.status == MANO_OK) {
            for (size_t index = 0U; index < count; ++index) {
                const char *name = names[index];

                const mano_text_result_t other =
                    mano_name_folded(name, name != NULL ? strlen(name) : 0U);

                if (other.status == MANO_OK &&
                    strcmp(other.text, folded.text) == 0) {
                    taken = true;
                    free(other.text);
                    break;
                }

                free(other.text);
            }

            free(folded.text);
        }

        if (!taken) {
            break;
        }
    }

    free(folded_base.text);
    return (mano_text_result_t){MANO_OK, candidate};
}

static bool folded_name_conflict(const char *const *names,
                                 const char *const *ids, size_t count,
                                 const char *name, size_t name_size,
                                 const char *except_id, size_t except_id_size) {
    const mano_text_result_t candidate = mano_name_folded(name, name_size);

    if (candidate.status != MANO_OK || candidate.text[0] == '\0') {
        free(candidate.text);
        return false;
    }

    bool conflict = false;

    for (size_t index = 0U; index < count; ++index) {
        const char *current = names[index];
        const char *id = ids != NULL ? ids[index] : NULL;

        if (except_id_size != 0U && id != NULL &&
            strncmp(id, except_id, except_id_size) == 0 &&
            id[except_id_size] == '\0') {
            continue;
        }

        const mano_text_result_t folded =
            mano_name_folded(current, current != NULL ? strlen(current) : 0U);

        if (folded.status == MANO_OK &&
            strcmp(folded.text, candidate.text) == 0) {
            conflict = true;
            free(folded.text);
            break;
        }

        free(folded.text);
    }

    free(candidate.text);
    return conflict;
}

bool mano_store_character_name_taken(const mano_store_t *store,
                                     const char *name, size_t name_size,
                                     const char *except_id,
                                     size_t except_id_size) {
    if (store == NULL) {
        return false;
    }

    const size_t count = store->characters.count;
    const char **names = calloc(count != 0U ? count : 1U, sizeof(char *));
    const char **ids = calloc(count != 0U ? count : 1U, sizeof(char *));

    if (names == NULL || ids == NULL) {
        free(names);
        free(ids);
        return false;
    }

    for (size_t index = 0U; index < count; ++index) {
        names[index] = store->characters.items[index].name;
        ids[index] = store->characters.items[index].id;
    }

    const bool taken = folded_name_conflict(names, ids, count, name, name_size,
                                            except_id, except_id_size);

    free(names);
    free(ids);
    return taken;
}

bool mano_store_map_name_taken(const mano_store_t *store, const char *name,
                               size_t name_size, const char *except_id,
                               size_t except_id_size) {
    if (store == NULL) {
        return false;
    }

    const size_t count = store->maps.count;
    const char **names = calloc(count != 0U ? count : 1U, sizeof(char *));
    const char **ids = calloc(count != 0U ? count : 1U, sizeof(char *));

    if (names == NULL || ids == NULL) {
        free(names);
        free(ids);
        return false;
    }

    for (size_t index = 0U; index < count; ++index) {
        names[index] = store->maps.items[index].name;
        ids[index] = store->maps.items[index].id;
    }

    const bool taken = folded_name_conflict(names, ids, count, name, name_size,
                                            except_id, except_id_size);

    free(names);
    free(ids);
    return taken;
}

mano_status_t mano_store_character_create(mano_store_t *store, size_t *out) {
    if (store == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const char *base = localized(mano_i18n_embedded_key_characterNew);

    const char **names =
        calloc(store->characters.count != 0U ? store->characters.count : 1U,
               sizeof(char *));

    if (names == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < store->characters.count; ++index) {
        names[index] = store->characters.items[index].name;
    }

    const mano_text_result_t name = free_name(
        names, store->characters.count, base, base != NULL ? strlen(base) : 0U);

    free(names);

    if (name.status != MANO_OK) {
        return name.status;
    }

    if (mano_list_reserve((void **)&store->characters.items,
                          &store->characters.capacity,
                          store->characters.count + 1U,
                          sizeof(mano_character_t)) != MANO_OK) {
        free(name.text);
        return MANO_ERR_ALLOC;
    }

    mano_character_t *created =
        &store->characters.items[store->characters.count];

    mano_status_t status = mano_character_init(created);

    if (status == MANO_OK) {
        status = mano_text_clone(name.text, &created->id);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(name.text, &created->name);
    }

    free(name.text);

    if (status != MANO_OK) {
        mano_character_destroy(created);
        return status;
    }

    created->color[0] = 140U;
    created->color[1] = 160U;
    created->color[2] = 255U;
    created->gender = MANO_GENDER_OTHER;
    created->speech_language = MANO_TTS_LANGUAGE_ORIGINAL;

    const mano_text_result_t dir = mano_store_character_dir(store, created);

    if (dir.status == MANO_OK) {
        (void)mano_file_io_make_dir(dir.text, strlen(dir.text));
        free(dir.text);
    }

    (void)mano_store_character_save(store, created);
    *out = store->characters.count;
    store->characters.count += 1U;
    return MANO_OK;
}

mano_status_t mano_store_map_create(mano_store_t *store, size_t *out) {
    if (store == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const char *base = localized(mano_i18n_embedded_key_mapNew);

    const char **names = calloc(
        store->maps.count != 0U ? store->maps.count : 1U, sizeof(char *));

    if (names == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < store->maps.count; ++index) {
        names[index] = store->maps.items[index].name;
    }

    const mano_text_result_t name = free_name(names, store->maps.count, base,
                                              base != NULL ? strlen(base) : 0U);

    free(names);

    if (name.status != MANO_OK) {
        return name.status;
    }

    if (mano_list_reserve((void **)&store->maps.items, &store->maps.capacity,
                          store->maps.count + 1U,
                          sizeof(mano_map_t)) != MANO_OK) {
        free(name.text);
        return MANO_ERR_ALLOC;
    }

    mano_map_t *created = &store->maps.items[store->maps.count];
    mano_status_t status = mano_map_init(created);

    if (status == MANO_OK) {
        status = mano_text_clone(name.text, &created->id);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(name.text, &created->name);
    }

    free(name.text);

    if (status != MANO_OK) {
        mano_map_destroy(created);
        return status;
    }

    const mano_text_result_t dir = mano_store_map_dir(store, created);

    if (dir.status == MANO_OK) {
        (void)mano_file_io_make_dir(dir.text, strlen(dir.text));
        free(dir.text);
    }

    (void)mano_store_map_save(store, created);
    *out = store->maps.count;
    store->maps.count += 1U;
    return MANO_OK;
}

mano_status_t mano_store_character_reload(mano_store_t *store, const char *id,
                                          size_t id_size, size_t *out) {
    if (store == NULL || id == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t relative_size = sizeof("characters/") - 1U + id_size;
    char *relative = malloc(relative_size + 1U);

    if (relative == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(relative, "characters/", sizeof("characters/") - 1U);
    memcpy(relative + sizeof("characters/") - 1U, id, id_size);
    relative[relative_size] = '\0';

    const mano_text_result_t directory =
        mano_store_path(store, relative, relative_size);

    free(relative);

    if (directory.status != MANO_OK) {
        return directory.status;
    }

    mano_character_t parsed = {0};
    bool repaired = false;

    const mano_status_t status = mano_storage_json_parse_character(
        directory.text, strlen(directory.text), id, id_size, &parsed,
        &repaired);

    free(directory.text);

    if (status != MANO_OK) {
        return status;
    }

    if (repaired) {
        (void)mano_store_character_save(store, &parsed);
    }

    for (size_t index = 0U; index < store->characters.count; ++index) {
        if (store->characters.items[index].id != NULL &&
            strcmp(store->characters.items[index].id, parsed.id) == 0) {
            mano_character_destroy(&store->characters.items[index]);
            store->characters.items[index] = parsed;
            *out = index;
            return MANO_OK;
        }
    }

    if (mano_list_reserve((void **)&store->characters.items,
                          &store->characters.capacity,
                          store->characters.count + 1U,
                          sizeof(mano_character_t)) != MANO_OK) {
        mano_character_destroy(&parsed);
        return MANO_ERR_ALLOC;
    }

    store->characters.items[store->characters.count] = parsed;
    *out = store->characters.count;
    store->characters.count += 1U;
    return MANO_OK;
}

mano_status_t mano_store_map_reload(mano_store_t *store, const char *id,
                                    size_t id_size, size_t *out) {
    if (store == NULL || id == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t relative_size = sizeof("maps/") - 1U + id_size;
    char *relative = malloc(relative_size + 1U);

    if (relative == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(relative, "maps/", sizeof("maps/") - 1U);
    memcpy(relative + sizeof("maps/") - 1U, id, id_size);
    relative[relative_size] = '\0';

    const mano_text_result_t directory =
        mano_store_path(store, relative, relative_size);

    free(relative);

    if (directory.status != MANO_OK) {
        return directory.status;
    }

    mano_map_t parsed = {0};
    bool repaired = false;

    const mano_status_t status =
        mano_storage_json_parse_map(directory.text, strlen(directory.text), id,
                                    id_size, &parsed, &repaired);

    free(directory.text);

    if (status != MANO_OK) {
        return status;
    }

    if (repaired) {
        (void)mano_store_map_save(store, &parsed);
    }

    for (size_t index = 0U; index < store->maps.count; ++index) {
        if (store->maps.items[index].id != NULL &&
            strcmp(store->maps.items[index].id, parsed.id) == 0) {
            mano_map_destroy(&store->maps.items[index]);
            store->maps.items[index] = parsed;
            *out = index;
            return MANO_OK;
        }
    }

    if (mano_list_reserve((void **)&store->maps.items, &store->maps.capacity,
                          store->maps.count + 1U,
                          sizeof(mano_map_t)) != MANO_OK) {
        mano_map_destroy(&parsed);
        return MANO_ERR_ALLOC;
    }

    store->maps.items[store->maps.count] = parsed;
    *out = store->maps.count;
    store->maps.count += 1U;
    return MANO_OK;
}

mano_status_t mano_store_script_create(mano_store_t *store, const char *name,
                                       size_t name_size, size_t *out) {
    (void)name_size;

    if (store == NULL || name == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mano_list_reserve((void **)&store->scripts.items,
                          &store->scripts.capacity, store->scripts.count + 1U,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    mano_script_document_t *created =
        &store->scripts.items[store->scripts.count];

    mano_status_t status = mano_script_document_init(created);

    if (status == MANO_OK) {
        status = mano_text_clone(name, &created->id);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(name, &created->name);
    }

    if (status != MANO_OK) {
        mano_script_document_destroy(created);
        return status;
    }

    *out = store->scripts.count;
    store->scripts.count += 1U;
    return MANO_OK;
}
