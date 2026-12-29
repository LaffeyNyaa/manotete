#include "manotete/engine/core/background_task_set.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <threads.h>

// An empty set owns no entries; the first start allocates this many slots.
enum { BACKGROUND_TASK_SET_INITIAL_CAPACITY = 4 };

// Entries are allocated one by one and tracked by pointer so the array can
// grow without ever copying an atomic object, which memcpy may not touch.
typedef struct background_task_entry {
    thrd_t thread;
    atomic_bool finished;
    mano_background_task_t job;
} background_task_entry;

// The lock lives behind a pointer so the const `size` accessor can still take
// it without casting the qualifier away from the handle itself.
struct mano_background_task_set {
    mtx_t *mutex;
    background_task_entry **entries;
    size_t size;
    size_t capacity;
};

static int background_task_worker(void *context) {
    background_task_entry *entry = context;

    if (entry->job.run != NULL) {
        entry->job.run(entry->job.context);
    }

    atomic_store(&entry->finished, true);
    return 0;
}

static bool background_task_set_reserve(mano_background_task_set_t *set,
                                        size_t needed) {
    if (needed <= set->capacity) {
        return true;
    }

    size_t capacity = set->capacity == 0U ? BACKGROUND_TASK_SET_INITIAL_CAPACITY
                                          : set->capacity;

    while (capacity < needed) {
        if (capacity > (SIZE_MAX / 2U) ||
            capacity * 2U > (SIZE_MAX / sizeof(*set->entries))) {
            return false;
        }

        capacity *= 2U;
    }

    background_task_entry **grown = (background_task_entry **)realloc(
        (void *)set->entries, capacity * sizeof(*set->entries));

    if (grown == NULL) {
        return false;
    }

    set->entries = grown;
    set->capacity = capacity;
    return true;
}

mano_status_t
mano_background_task_set_create(mano_background_task_set_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_background_task_set_t *set = calloc(1U, sizeof(*set));

    if (set == NULL) {
        return MANO_ERR_ALLOC;
    }

    set->mutex = calloc(1U, sizeof(*set->mutex));

    if (set->mutex == NULL) {
        free(set);
        return MANO_ERR_ALLOC;
    }

    if (mtx_init(set->mutex, mtx_plain) != thrd_success) {
        free(set->mutex);
        free(set);
        return MANO_ERR_STATE;
    }

    *out = set;
    return MANO_OK;
}

void mano_background_task_set_destroy(mano_background_task_set_t *set) {
    if (set == NULL) {
        return;
    }

    mano_background_task_set_join_all(set);
    mtx_destroy(set->mutex);
    free(set->mutex);
    free(set);
}

mano_status_t mano_background_task_set_start(mano_background_task_set_t *set,
                                             mano_background_task_t job) {
    if (set == NULL || job.run == NULL) {
        return MANO_ERR_INVALID;
    }

    background_task_entry *entry = calloc(1U, sizeof(*entry));

    if (entry == NULL) {
        return MANO_ERR_ALLOC;
    }

    entry->job = job;
    atomic_init(&entry->finished, false);

    (void)mtx_lock(set->mutex);

    if (!background_task_set_reserve(set, set->size + 1U)) {
        (void)mtx_unlock(set->mutex);
        free(entry);
        return MANO_ERR_ALLOC;
    }

    if (thrd_create(&entry->thread, background_task_worker, entry) !=
        thrd_success) {
        (void)mtx_unlock(set->mutex);
        free(entry);
        return MANO_ERR_STATE;
    }

    set->entries[set->size] = entry;
    ++set->size;
    (void)mtx_unlock(set->mutex);
    return MANO_OK;
}

void mano_background_task_set_reap(mano_background_task_set_t *set) {
    if (set == NULL) {
        return;
    }

    (void)mtx_lock(set->mutex);

    size_t kept = 0U;

    for (size_t index = 0U; index < set->size; ++index) {
        background_task_entry *entry = set->entries[index];

        // Joining a worker whose flag is already set cannot block, so the
        // lock may stay held across the join.
        if (!atomic_load(&entry->finished)) {
            set->entries[kept] = entry;
            ++kept;
            continue;
        }

        (void)thrd_join(entry->thread, NULL);
        free(entry);
    }

    set->size = kept;
    (void)mtx_unlock(set->mutex);
}

void mano_background_task_set_join_all(mano_background_task_set_t *set) {
    if (set == NULL) {
        return;
    }

    (void)mtx_lock(set->mutex);

    background_task_entry **entries = set->entries;
    const size_t size = set->size;

    set->entries = NULL;
    set->size = 0U;
    set->capacity = 0U;
    (void)mtx_unlock(set->mutex);

    for (size_t index = 0U; index < size; ++index) {
        (void)thrd_join(entries[index]->thread, NULL);
        free(entries[index]);
    }

    free((void *)entries);
}

size_t mano_background_task_set_size(const mano_background_task_set_t *set) {
    if (set == NULL) {
        return 0U;
    }

    (void)mtx_lock(set->mutex);
    const size_t size = set->size;
    (void)mtx_unlock(set->mutex);
    return size;
}
