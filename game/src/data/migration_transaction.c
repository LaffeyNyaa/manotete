#include "manotete/game/data/migration_transaction.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"

typedef struct migration_entry {
    char *from;
    char *temporary;
    char *to;
    bool committed;
} migration_entry_t;

struct mano_migration_transaction {
    mano_character_list_t characters;
    mano_map_list_t maps;
    mano_script_list_t scripts;
    migration_entry_t *items;
    size_t count;
    size_t capacity;
};

static void entry_clear(migration_entry_t *entry) {
    free(entry->from);
    free(entry->temporary);
    free(entry->to);
    *entry = (migration_entry_t){NULL, NULL, NULL, false};
}

static void entries_clear(mano_migration_transaction_t *journal) {
    for (size_t index = 0U; index < journal->count; ++index) {
        entry_clear(&journal->items[index]);
    }

    free(journal->items);
    journal->items = NULL;
    journal->count = 0U;
    journal->capacity = 0U;
}

static void backups_clear(mano_migration_transaction_t *journal) {
    for (size_t index = 0U; index < journal->characters.count; ++index) {
        mano_character_destroy(&journal->characters.items[index]);
    }

    free(journal->characters.items);

    for (size_t index = 0U; index < journal->maps.count; ++index) {
        mano_map_destroy(&journal->maps.items[index]);
    }

    free(journal->maps.items);

    for (size_t index = 0U; index < journal->scripts.count; ++index) {
        mano_script_document_destroy(&journal->scripts.items[index]);
    }

    free(journal->scripts.items);
    journal->characters = (mano_character_list_t){NULL, 0U, 0U};
    journal->maps = (mano_map_list_t){NULL, 0U, 0U};
    journal->scripts = (mano_script_list_t){NULL, 0U, 0U};
}

static bool copy_backups(mano_migration_transaction_t *journal,
                         const mano_store_t *data) {
    const mano_character_list_t *characters = mano_store_characters(data);
    const mano_map_list_t *maps = mano_store_maps(data);
    const mano_script_list_t *scripts = mano_store_scripts(data);

    if (characters == NULL || maps == NULL || scripts == NULL) {
        return false;
    }

    if (characters->count != 0U &&
        mano_list_reserve((void **)&journal->characters.items,
                          &journal->characters.capacity, characters->count,
                          sizeof(mano_character_t)) != MANO_OK) {
        return false;
    }

    for (size_t index = 0U; index < characters->count; ++index) {
        if (mano_character_clone(
                &characters->items[index],
                &journal->characters.items[journal->characters.count]) !=
            MANO_OK) {
            return false;
        }

        journal->characters.count += 1U;
    }

    if (maps->count != 0U &&
        mano_list_reserve((void **)&journal->maps.items,
                          &journal->maps.capacity, maps->count,
                          sizeof(mano_map_t)) != MANO_OK) {
        return false;
    }

    for (size_t index = 0U; index < maps->count; ++index) {
        if (mano_map_clone(&maps->items[index],
                           &journal->maps.items[journal->maps.count]) !=
            MANO_OK) {
            return false;
        }

        journal->maps.count += 1U;
    }

    if (scripts->count != 0U &&
        mano_list_reserve((void **)&journal->scripts.items,
                          &journal->scripts.capacity, scripts->count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        return false;
    }

    for (size_t index = 0U; index < scripts->count; ++index) {
        if (mano_script_document_clone(
                &scripts->items[index],
                &journal->scripts.items[journal->scripts.count]) != MANO_OK) {
            return false;
        }

        journal->scripts.count += 1U;
    }

    return true;
}

mano_status_t
mano_migration_transaction_create(const mano_store_t *data,
                                  mano_migration_transaction_t **out) {
    if (data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_migration_transaction_t *journal = calloc(1U, sizeof(*journal));

    if (journal == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (!copy_backups(journal, data)) {
        backups_clear(journal);
        free(journal);
        return MANO_ERR_ALLOC;
    }

    *out = journal;
    return MANO_OK;
}

void mano_migration_transaction_destroy(mano_migration_transaction_t *journal) {
    if (journal == NULL) {
        return;
    }

    entries_clear(journal);
    backups_clear(journal);
    free(journal);
}

bool mano_migration_transaction_stage_folder(
    mano_migration_transaction_t *journal, const char *from, size_t from_size,
    const char *to, size_t to_size) {
    if (journal == NULL || from == NULL || to == NULL) {
        return false;
    }

    const mano_text_result_t temporary = mano_file_temp_path(from, from_size);

    if (temporary.status != MANO_OK) {
        return false;
    }

    const mano_file_path_pair_t move = {from, from_size, temporary.text,
                                        strlen(temporary.text)};

    const bool moved = mano_file_io_rename(&move) == MANO_OK;

    if (!moved) {
        free(temporary.text);
        return false;
    }

    if (mano_list_reserve((void **)&journal->items, &journal->capacity,
                          journal->count + 1U,
                          sizeof(migration_entry_t)) != MANO_OK) {
        const mano_file_path_pair_t undo = {
            temporary.text, strlen(temporary.text), from, from_size};

        (void)mano_file_io_rename(&undo);
        free(temporary.text);
        return false;
    }

    migration_entry_t *entry = &journal->items[journal->count];
    entry->from = NULL;
    entry->temporary = temporary.text;
    entry->to = NULL;
    entry->committed = false;

    if (mano_text_copy(from, from_size, &entry->from) == MANO_OK &&
        mano_text_copy(to, to_size, &entry->to) == MANO_OK) {
        journal->count += 1U;
        return true;
    }

    const mano_file_path_pair_t undo = {temporary.text, strlen(temporary.text),
                                        from, from_size};

    (void)mano_file_io_rename(&undo);
    entry_clear(entry);
    return false;
}

bool mano_migration_transaction_commit(mano_migration_transaction_t *journal) {
    if (journal == NULL) {
        return false;
    }

    for (size_t index = 0U; index < journal->count; ++index) {
        migration_entry_t *entry = &journal->items[index];

        const mano_file_path_pair_t move = {entry->temporary,
                                            strlen(entry->temporary), entry->to,
                                            strlen(entry->to)};

        if (mano_file_io_rename(&move) != MANO_OK) {
            return false;
        }

        entry->committed = true;
    }

    return true;
}

static void rollback_folders(mano_migration_transaction_t *journal) {
    for (size_t reverse = journal->count; reverse > 0U; --reverse) {
        migration_entry_t *entry = &journal->items[reverse - 1U];

        if (entry->committed) {
            const mano_file_path_pair_t back = {entry->to, strlen(entry->to),
                                                entry->temporary,
                                                strlen(entry->temporary)};

            (void)mano_file_io_rename(&back);
            entry->committed = false;
        }

        const mano_file_path_pair_t restore = {
            entry->temporary, strlen(entry->temporary), entry->from,
            strlen(entry->from)};

        (void)mano_file_io_rename(&restore);
    }

    entries_clear(journal);
}

void mano_migration_transaction_rollback(mano_migration_transaction_t *journal,
                                         const mano_store_t *data) {
    if (journal == NULL || data == NULL) {
        return;
    }

    rollback_folders(journal);
    (void)mano_store_characters_replace(data, &journal->characters);
    (void)mano_store_maps_replace(data, &journal->maps);
    (void)mano_store_scripts_replace(data, &journal->scripts);

    const mano_character_list_t *characters = mano_store_characters(data);

    for (size_t index = 0U; index < characters->count; ++index) {
        (void)mano_store_character_save(data, &characters->items[index]);
    }

    const mano_map_list_t *maps = mano_store_maps(data);

    for (size_t index = 0U; index < maps->count; ++index) {
        (void)mano_store_map_save(data, &maps->items[index]);
    }

    const mano_script_list_t *scripts = mano_store_scripts(data);

    for (size_t index = 0U; index < scripts->count; ++index) {
        (void)mano_store_script_save_document(data, &scripts->items[index]);
    }
}
