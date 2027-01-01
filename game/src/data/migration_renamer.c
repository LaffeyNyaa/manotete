#include "manotete/game/data/migration_renamer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/migration_transaction.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#define MANO_MIGRATION_PREFIX_CAPACITY 128U

static size_t bounded_length(const char *text, size_t size) {
    if (text == NULL) {
        return 0U;
    }

    const char *end = memchr(text, '\0', size);
    return end != NULL ? (size_t)(end - text) : size;
}

static bool folded_in_list(const mano_asset_list_t *taken, const char *folded) {
    for (size_t index = 0U; index < taken->count; ++index) {
        if (strcmp(taken->items[index], folded) == 0) {
            return true;
        }
    }

    return false;
}

static bool claim_folded(mano_asset_list_t *taken, const char *folded) {
    if (mano_list_reserve((void **)&taken->items, &taken->capacity,
                          taken->count + 1U, sizeof(char *)) != MANO_OK) {
        return false;
    }

    char *copy = NULL;

    if (mano_text_copy(folded, strlen(folded), &copy) != MANO_OK) {
        return false;
    }

    taken->items[taken->count] = copy;
    taken->count += 1U;
    return true;
}

mano_status_t mano_migration_renamer_unique_name(const mano_asset_list_t *taken,
                                                 const char *base,
                                                 size_t base_size, char **out) {
    if (taken == NULL || out == NULL || (base == NULL && base_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    char *candidate = NULL;
    mano_status_t status = mano_text_copy(base, base_size, &candidate);

    if (status != MANO_OK) {
        return status;
    }

    for (size_t suffix = 2U;; ++suffix) {
        const mano_text_result_t folded =
            mano_name_folded(candidate, strlen(candidate));

        if (folded.status != MANO_OK) {
            free(candidate);
            return folded.status;
        }

        const bool taken_name = folded_in_list(taken, folded.text);
        const bool claimed = !taken_name && claim_folded(taken, folded.text);
        free(folded.text);

        if (taken_name || claimed) {
            if (claimed) {
                *out = candidate;
                return MANO_OK;
            }

            free(candidate);
            return MANO_ERR_ALLOC;
        }

        char tail[32];
        const int tail_length = snprintf(tail, sizeof(tail), " %zu", suffix);

        if (tail_length <= 0 || (size_t)tail_length >= sizeof(tail)) {
            free(candidate);
            return MANO_ERR_RANGE;
        }

        const mano_text_result_t fitted =
            mano_name_fit(base, base_size, (size_t)tail_length);

        if (fitted.status != MANO_OK) {
            free(candidate);
            return fitted.status;
        }

        size_t length = strlen(fitted.text);

        while (length != 0U && (fitted.text[length - 1U] == '.' ||
                                fitted.text[length - 1U] == ' ')) {
            --length;
        }

        const size_t next_size = length + (size_t)tail_length;
        char *next = malloc(next_size + 1U);

        if (next == NULL) {
            free(fitted.text);
            free(candidate);
            return MANO_ERR_ALLOC;
        }

        memcpy(next, fitted.text, length);
        memcpy(next + length, tail, (size_t)tail_length);
        next[next_size] = '\0';
        free(fitted.text);
        free(candidate);
        candidate = next;
    }
}

bool mano_migration_renamer_character_name_changed(const mano_character_t *item,
                                                   const char *desired,
                                                   size_t desired_size) {
    if (item == NULL || (desired == NULL && desired_size != 0U)) {
        return false;
    }

    const size_t length = bounded_length(desired, desired_size);

    return !mano_text_same(item->id, desired) ||
           !mano_text_same(item->name, desired) ||
           (desired != NULL && desired_size != length);
}

bool mano_migration_renamer_map_name_changed(const mano_map_t *item,
                                             const char *desired,
                                             size_t desired_size) {
    if (item == NULL || (desired == NULL && desired_size != 0U)) {
        return false;
    }

    const size_t length = bounded_length(desired, desired_size);

    return !mano_text_same(item->id, desired) ||
           !mano_text_same(item->name, desired) ||
           (desired != NULL && desired_size != length);
}

bool mano_migration_renamer_script_name_changed(
    const mano_script_document_t *item, const char *desired,
    size_t desired_size) {
    if (item == NULL || (desired == NULL && desired_size != 0U)) {
        return false;
    }

    const size_t length = bounded_length(desired, desired_size);

    return !mano_text_same(item->id, desired) ||
           !mano_text_same(item->name, desired) ||
           (desired != NULL && desired_size != length);
}

bool mano_migration_renamer_stage_folder_moves(
    const mano_store_t *data, const mano_migration_transaction_t *journal,
    const char *category, size_t category_size, const mano_asset_list_t *ids,
    const mano_asset_list_t *desired) {
    if (data == NULL || journal == NULL || category == NULL || ids == NULL ||
        desired == NULL || ids->count != desired->count) {
        return false;
    }

    for (size_t index = 0U; index < ids->count; ++index) {
        if (mano_text_same(ids->items[index], desired->items[index])) {
            continue;
        }

        char from_rel[MANO_MIGRATION_PREFIX_CAPACITY];
        char to_rel[MANO_MIGRATION_PREFIX_CAPACITY];

        const int from_length =
            snprintf(from_rel, sizeof(from_rel), "%.*s/%s", (int)category_size,
                     category, ids->items[index]);

        const int to_length =
            snprintf(to_rel, sizeof(to_rel), "%.*s/%s", (int)category_size,
                     category, desired->items[index]);

        if (from_length <= 0 || (size_t)from_length >= sizeof(from_rel) ||
            to_length <= 0 || (size_t)to_length >= sizeof(to_rel)) {
            mano_migration_transaction_rollback(journal, data);
            return false;
        }

        const mano_text_result_t from =
            mano_store_path(data, from_rel, (size_t)from_length);

        const mano_text_result_t to =
            mano_store_path(data, to_rel, (size_t)to_length);

        bool staged = false;

        if (from.status == MANO_OK && from.text != NULL &&
            to.status == MANO_OK && to.text != NULL) {
            staged = mano_migration_transaction_stage_folder(
                journal, from.text, strlen(from.text), to.text,
                strlen(to.text));
        }

        free(from.text);
        free(to.text);

        if (!staged) {
            mano_migration_transaction_rollback(journal, data);
            return false;
        }
    }

    return true;
}

bool mano_migration_renamer_rename_character(const mano_store_t *data,
                                             const mano_character_t *item,
                                             const char *desired,
                                             size_t desired_size) {
    if (data == NULL || item == NULL ||
        (desired == NULL && desired_size != 0U)) {
        return false;
    }

    if (!mano_text_same(item->id, desired)) {
        const mano_id_pair_t rename = {item->id, (char *)desired};
        mano_entity_paths_rewrite_character_paths(item, &rename);
        (void)mano_text_assign(&item->id, desired, desired_size);
    }

    (void)mano_text_assign(&item->name, desired, desired_size);
    return mano_store_character_save(data, item);
}

bool mano_migration_renamer_rename_map(const mano_store_t *data,
                                       const mano_map_t *item,
                                       const char *desired,
                                       size_t desired_size) {
    if (data == NULL || item == NULL ||
        (desired == NULL && desired_size != 0U)) {
        return false;
    }

    if (!mano_text_same(item->id, desired)) {
        const mano_id_pair_t rename = {item->id, (char *)desired};
        mano_entity_paths_rewrite_map_paths(item, &rename);
        (void)mano_text_assign(&item->id, desired, desired_size);
    }

    (void)mano_text_assign(&item->name, desired, desired_size);
    return mano_store_map_save(data, item);
}

bool mano_migration_renamer_rename_script(const mano_store_t *data,
                                          const mano_script_document_t *item,
                                          const char *desired,
                                          size_t desired_size,
                                          const mano_id_pair_list_t *characters,
                                          const mano_id_pair_list_t *maps) {
    if (data == NULL || item == NULL ||
        (desired == NULL && desired_size != 0U)) {
        return false;
    }

    const bool references =
        mano_entity_paths_rewrite_script_references(item, characters, maps);

    bool snapshot_moved = false;

    if (characters != NULL) {
        for (size_t index = 0U; index < characters->count; ++index) {
            const mano_id_pair_t *pair = &characters->items[index];

            if (!mano_script_snapshot_has_character(
                    item, pair->from,
                    pair->from != NULL ? strlen(pair->from) : 0U)) {
                continue;
            }

            if (!mano_script_snapshot_rename_character_folder(
                    data, item->id, item->id != NULL ? strlen(item->id) : 0U,
                    pair)) {
                return false;
            }

            mano_script_snapshot_rename_character(item, pair);
            snapshot_moved = true;
        }
    }

    if (maps != NULL) {
        for (size_t index = 0U; index < maps->count; ++index) {
            const mano_id_pair_t *pair = &maps->items[index];

            const bool held =
                item->snapshot.has_bound_map &&
                mano_text_same(item->snapshot.bound_map.id, pair->from);

            mano_script_snapshot_rename_map(item, pair);
            snapshot_moved = snapshot_moved || held;
        }
    }

    if (!references && !snapshot_moved &&
        !mano_migration_renamer_script_name_changed(item, desired,
                                                    desired_size)) {
        return true;
    }

    if (!mano_text_same(item->id, desired)) {
        const mano_id_pair_t rename = {item->id, (char *)desired};
        mano_entity_paths_rewrite_script_voice_paths(item, &rename);
        (void)mano_text_assign(&item->id, desired, desired_size);
    }

    (void)mano_text_assign(&item->name, desired, desired_size);

    // The sidecar documents follow the rewritten paths; the const save below
    // covers only script.json, so a migration must not re-merge the library
    // into the snapshot either.
    (void)mano_script_snapshot_write(data, item);
    return mano_store_script_save_document(data, item);
}
