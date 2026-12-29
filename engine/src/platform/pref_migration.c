#include "manotete/engine/platform/pref_migration.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/engine/platform/migration_file_ops.h"
#include "manotete/engine/platform/paths.h"

#define LEGACY_DIRECTORY "Manotete"
#define ALL_PATTERN "*"
#define BACKUP_SUFFIX ".migrated-backup"
#define TOKENED_BACKUP_SUFFIX ".migrated-backup-"
#define BACKUP_TOKEN_LENGTH 6U

// One destination that was occupied and whose occupier was renamed aside.
typedef struct moved_aside {
    char *name;
    char *backup;
} moved_aside;

// A list of owned NUL-terminated names, used for the entries one listing
// found and for the names whose move failed.
typedef struct name_list {
    char **items;
    size_t count;
    size_t capacity;
} name_list;

// The planned moves; the three texts of every entry are owned here.
typedef struct move_list {
    mano_migration_entry_t *items;
    size_t count;
    size_t capacity;
} move_list;

// The destinations whose occupier was renamed aside.
typedef struct conflict_list {
    moved_aside *items;
    size_t count;
    size_t capacity;
} conflict_list;

struct mano_pref_migration {
    char *base;
    size_t base_size;
    char *nested;
    size_t nested_size;
    move_list plan;
    conflict_list conflicts;
    name_list failed;
    size_t step;
    bool leftover;
};

// @return An owned NUL-terminated copy of the first `size` bytes at `data`, or
// NULL when allocation fails.
static char *copy_text(const char *data, size_t size) {
    if (data == NULL && size != 0U) {
        return NULL;
    }

    char *text = malloc(size + 1U);

    if (text == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(text, data, size);
    }

    text[size] = '\0';
    return text;
}

static bool name_list_push(name_list *list, const char *text, size_t size) {
    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 16U : list->capacity * 2U;

        if (capacity < list->capacity) {
            return false;
        }

        char **grown = realloc(list->items, capacity * sizeof(char *));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = capacity;
    }

    char *copy = copy_text(text, size);

    if (copy == NULL) {
        return false;
    }

    list->items[list->count++] = copy;
    return true;
}

static void name_list_release(name_list *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static void release_move(mano_migration_entry_t *move) {
    free(move->name);
    free(move->source);
    free(move->destination);
    move->name = NULL;
    move->source = NULL;
    move->destination = NULL;
}

static void move_list_release(move_list *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        release_move(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool move_list_push(move_list *list, mano_migration_entry_t move) {
    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 16U : list->capacity * 2U;

        if (capacity < list->capacity) {
            return false;
        }

        mano_migration_entry_t *grown =
            realloc(list->items, capacity * sizeof(mano_migration_entry_t));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = capacity;
    }

    list->items[list->count++] = move;
    return true;
}

static void conflict_list_release(conflict_list *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].name);
        free(list->items[index].backup);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool conflict_list_push(conflict_list *list, moved_aside aside) {
    if (list->count == list->capacity) {
        const size_t capacity =
            list->capacity == 0U ? 16U : list->capacity * 2U;

        if (capacity < list->capacity) {
            return false;
        }

        moved_aside *grown =
            realloc(list->items, capacity * sizeof(moved_aside));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = capacity;
    }

    list->items[list->count++] = aside;
    return true;
}

// Collects one entry name of the nested directory into the list the plan is
// built from.
typedef struct name_collection {
    name_list *names;
    bool failed;
} name_collection;

static bool collect_name(const char *name, size_t name_size, bool is_directory,
                         void *user) {
    (void)is_directory;

    name_collection *collection = user;

    if (!name_list_push(collection->names, name, name_size)) {
        collection->failed = true;
        return false;
    }

    return true;
}

// Stops at the first entry, which is all the leftover check needs to know.
static bool mark_entry(const char *name, size_t name_size, bool is_directory,
                       void *user) {
    (void)name;
    (void)name_size;
    (void)is_directory;

    bool *any = user;
    *any = true;
    return false;
}

// @return An owned copy of the text after the last separator of `path`, or
// NULL when allocation fails.
static char *final_segment(const char *path, size_t path_size) {
    size_t start = 0U;

    for (size_t index = 0U; index < path_size; ++index) {
        const char character = path[index];

        if (character == '/' || character == '\\') {
            start = index + 1U;
        }
    }

    return copy_text(path + start, path_size - start);
}

static void record_failure(mano_pref_migration_t *migration, const char *name,
                           size_t name_size) {
    (void)name_list_push(&migration->failed, name, name_size);
}

mano_text_result_t mano_pref_migration_backup_name(const char *destination,
                                                   size_t destination_size) {
    mano_text_result_t empty = {MANO_ERR_INVALID, NULL};

    if (destination == NULL && destination_size != 0U) {
        return empty;
    }

    const size_t suffix_size = sizeof(BACKUP_SUFFIX) - 1U;
    char *plain = malloc(destination_size + suffix_size + 1U);

    if (plain == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (destination_size > 0U) {
        memcpy(plain, destination, destination_size);
    }

    memcpy(plain + destination_size, BACKUP_SUFFIX, suffix_size + 1U);

    const size_t plain_size = destination_size + suffix_size;
    bool taken = false;

    if (mano_migration_file_ops_path_taken(plain, plain_size, &taken) !=
        MANO_OK) {
        free(plain);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    if (!taken) {
        return (mano_text_result_t){MANO_OK, plain};
    }

    free(plain);

    const mano_text_result_t token =
        mano_file_random_token(BACKUP_TOKEN_LENGTH);

    if (token.status != MANO_OK) {
        return token;
    }

    const size_t token_size = strlen(token.text);
    const size_t tokened_size = sizeof(TOKENED_BACKUP_SUFFIX) - 1U;
    const size_t total = destination_size + tokened_size + token_size;
    char *tokened = malloc(total + 1U);

    if (tokened == NULL) {
        free(token.text);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    size_t at = 0U;

    if (destination_size > 0U) {
        memcpy(tokened, destination, destination_size);
        at += destination_size;
    }

    memcpy(tokened + at, TOKENED_BACKUP_SUFFIX, tokened_size);
    at += tokened_size;
    memcpy(tokened + at, token.text, token_size + 1U);

    free(token.text);
    return (mano_text_result_t){MANO_OK, tokened};
}

mano_status_t mano_pref_migration_create(const char *base, size_t base_size,
                                         mano_pref_migration_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_pref_migration_t *migration =
        calloc(1U, sizeof(mano_pref_migration_t));

    if (migration == NULL) {
        return MANO_ERR_ALLOC;
    }

    migration->base = copy_text(base == NULL ? "" : base, base_size);
    migration->base_size = base_size;

    const mano_text_result_t nested =
        mano_file_join(base == NULL ? "" : base, base_size, LEGACY_DIRECTORY,
                       sizeof(LEGACY_DIRECTORY) - 1U);

    if (migration->base == NULL || nested.status != MANO_OK) {
        free(nested.text);
        mano_pref_migration_destroy(migration);
        return MANO_ERR_ALLOC;
    }

    migration->nested = nested.text;
    migration->nested_size = strlen(nested.text);

    name_list names = {NULL, 0U, 0U};
    name_collection collection = {&names, false};

    const mano_status_t listing = mano_file_io_entries(
        migration->nested, migration->nested_size, ALL_PATTERN,
        sizeof(ALL_PATTERN) - 1U, MANO_FILE_ENTRY_FILTER_ALL, collect_name,
        &collection);

    if (listing == MANO_ERR_ALLOC || collection.failed) {
        name_list_release(&names);
        mano_pref_migration_destroy(migration);
        return MANO_ERR_ALLOC;
    }

    // A missing or unreadable nested directory plans no moves, so a launch with
    // nothing to migrate never fails here.
    for (size_t index = 0U; index < names.count; ++index) {
        const char *name = names.items[index];
        const size_t name_size = strlen(name);

        mano_migration_entry_t move = {NULL, NULL, NULL};
        move.name = copy_text(name, name_size);

        const mano_text_result_t source = mano_file_join(
            migration->nested, migration->nested_size, name, name_size);

        const mano_text_result_t destination = mano_file_join(
            migration->base, migration->base_size, name, name_size);

        const bool built = move.name != NULL && source.status == MANO_OK &&
                           destination.status == MANO_OK;

        if (!built) {
            free(source.text);
            free(destination.text);
            release_move(&move);
            name_list_release(&names);
            mano_pref_migration_destroy(migration);
            return MANO_ERR_ALLOC;
        }

        move.source = source.text;
        move.destination = destination.text;

        if (!move_list_push(&migration->plan, move)) {
            release_move(&move);
            name_list_release(&names);
            mano_pref_migration_destroy(migration);
            return MANO_ERR_ALLOC;
        }
    }

    name_list_release(&names);
    *out = migration;
    return MANO_OK;
}

void mano_pref_migration_destroy(mano_pref_migration_t *migration) {
    if (migration == NULL) {
        return;
    }

    free(migration->base);
    free(migration->nested);
    move_list_release(&migration->plan);
    conflict_list_release(&migration->conflicts);
    name_list_release(&migration->failed);
    free(migration);
}

bool mano_pref_migration_pending(const mano_pref_migration_t *migration) {
    return migration != NULL && migration->step < migration->plan.count;
}

bool mano_pref_migration_needed(const mano_pref_migration_t *migration) {
    return migration != NULL && migration->plan.count > 0U;
}

mano_status_t
mano_pref_migration_progress(const mano_pref_migration_t *migration,
                             mano_migration_progress_t *out) {
    if (migration == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    out->step = migration->step;
    out->total = migration->plan.count;
    return MANO_OK;
}

mano_status_t mano_pref_migration_advance(mano_pref_migration_t *migration) {
    if (migration == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!mano_pref_migration_pending(migration)) {
        return MANO_OK;
    }

    const mano_migration_entry_t *entry =
        &migration->plan.items[migration->step];

    ++migration->step;

    const size_t destination_size = strlen(entry->destination);
    bool conflict = false;

    if (mano_migration_file_ops_path_taken(entry->destination, destination_size,
                                           &conflict) == MANO_OK &&
        conflict) {
        const mano_text_result_t backup = mano_pref_migration_backup_name(
            entry->destination, destination_size);

        if (backup.status != MANO_OK) {
            record_failure(migration, entry->name, strlen(entry->name));
            return MANO_OK;
        }

        bool renamed = false;

        (void)mano_migration_file_ops_rename(entry->destination,
                                             destination_size, backup.text,
                                             strlen(backup.text), &renamed);

        if (!renamed) {
            free(backup.text);
            record_failure(migration, entry->name, strlen(entry->name));
            return MANO_OK;
        }

        moved_aside aside = {NULL, NULL};
        aside.name = copy_text(entry->name, strlen(entry->name));
        aside.backup = final_segment(backup.text, strlen(backup.text));

        if (aside.name == NULL || aside.backup == NULL ||
            !conflict_list_push(&migration->conflicts, aside)) {
            free(aside.name);
            free(aside.backup);
        }

        free(backup.text);
    }

    const size_t source_size = strlen(entry->source);
    bool moved = false;

    (void)mano_migration_file_ops_rename(entry->source, source_size,
                                         entry->destination, destination_size,
                                         &moved);

    if (!moved) {
        record_failure(migration, entry->name, strlen(entry->name));
    }

    if (!mano_pref_migration_pending(migration)) {
        // Only an empty directory may be removed, so a half-moved nested folder
        // survives untouched for the next launch to retry.
        bool any_entry = false;

        (void)mano_file_io_entries(migration->nested, migration->nested_size,
                                   ALL_PATTERN, sizeof(ALL_PATTERN) - 1U,
                                   MANO_FILE_ENTRY_FILTER_ALL, mark_entry,
                                   &any_entry);

        const bool removed =
            mano_file_io_remove_quiet(migration->nested,
                                      migration->nested_size) == MANO_OK;

        migration->leftover = any_entry || !removed;
    }

    return MANO_OK;
}

mano_status_t
mano_pref_migration_log_summary(const mano_pref_migration_t *migration) {
    if (migration == NULL) {
        return MANO_ERR_INVALID;
    }

    if (!mano_pref_migration_needed(migration)) {
        return MANO_OK;
    }

    const size_t total = migration->plan.count;
    const size_t failed = migration->failed.count;
    const size_t moved = total - failed;

    // The log template spells its placeholder `%zu`, so the count is passed as
    // a plain size_t.
    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logMigrationMoved", moved);

    for (size_t index = 0U; index < migration->conflicts.count; ++index) {
        const moved_aside *conflict = &migration->conflicts.items[index];

        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logMigrationConflict",
                              conflict->name, conflict->backup);
    }

    for (size_t index = 0U; index < failed; ++index) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logMigrationEntryFailed",
                              migration->failed.items[index]);
    }

    if (migration->leftover) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logMigrationLeftover",
                              migration->nested);
    }

    return MANO_OK;
}

mano_status_t mano_pref_migration_run(bool *needed) {
    if (needed != NULL) {
        *needed = false;
    }

    const mano_text_result_t base = mano_paths_pref_directory();

    if (base.status != MANO_OK || base.text == NULL) {
        free(base.text);
        return base.status == MANO_OK ? MANO_ERR_IO : base.status;
    }

    const size_t base_size = strlen(base.text);

    if (base_size == 0U) {
        free(base.text);
        return MANO_ERR_IO;
    }

    mano_pref_migration_t *migration = NULL;

    const mano_status_t created =
        mano_pref_migration_create(base.text, base_size, &migration);

    free(base.text);

    if (created != MANO_OK) {
        return created;
    }

    const bool had_work = mano_pref_migration_needed(migration);

    if (needed != NULL) {
        *needed = had_work;
    }

    while (mano_pref_migration_pending(migration)) {
        (void)mano_pref_migration_advance(migration);
    }

    (void)mano_pref_migration_log_summary(migration);
    mano_pref_migration_destroy(migration);
    return MANO_OK;
}
