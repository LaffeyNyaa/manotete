#include "manotete/engine/core/task_pool.h"

#include <stdint.h>
#include <stdlib.h>
#include <threads.h>

// An empty ring owns no memory; the first push allocates this many slots.
enum { TASK_POOL_INITIAL_CAPACITY = 8 };

// One queued job: the work and the cleanup that frees whatever the work
// allocated when nobody polls the result.
typedef struct task_pool_item {
    mano_task_pool_job_t work;
    mano_task_pool_job_t discard;
} task_pool_item;

// A FIFO ring that grows by doubling.
typedef struct task_pool_ring {
    task_pool_item *items;
    size_t head;
    size_t size;
    size_t capacity;
} task_pool_ring;

// Held behind a pointer so a const pool handle can still lock it while
// reading the counters.
typedef struct task_pool_sync {
    mtx_t mutex;
    cnd_t wake;
} task_pool_sync;

struct mano_task_pool {
    task_pool_sync *sync;
    thrd_t *threads;
    int thread_count;
    task_pool_ring queued;
    task_pool_ring done;
    size_t running;
    bool stopping;
};

static bool task_pool_ring_push(task_pool_ring *ring, task_pool_item item) {
    if (ring->size == ring->capacity) {
        const size_t capacity = ring->capacity == 0U
                                    ? TASK_POOL_INITIAL_CAPACITY
                                    : ring->capacity * 2U;

        if (capacity <= ring->capacity ||
            capacity > (SIZE_MAX / sizeof(*ring->items))) {
            return false;
        }

        task_pool_item *items = malloc(capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        for (size_t index = 0U; index < ring->size; ++index) {
            items[index] = ring->items[(ring->head + index) % ring->capacity];
        }

        free(ring->items);
        ring->items = items;
        ring->head = 0U;
        ring->capacity = capacity;
    }

    ring->items[(ring->head + ring->size) % ring->capacity] = item;
    ++ring->size;
    return true;
}

static bool task_pool_ring_pop(task_pool_ring *ring, task_pool_item *item) {
    if (ring->size == 0U) {
        return false;
    }

    *item = ring->items[ring->head];
    ring->head = (ring->head + 1U) % ring->capacity;
    --ring->size;
    return true;
}

static void task_pool_ring_discard_all(task_pool_ring *ring) {
    for (size_t index = 0U; index < ring->size; ++index) {
        const task_pool_item item =
            ring->items[(ring->head + index) % ring->capacity];

        if (item.discard.run != NULL) {
            item.discard.run(item.discard.context);
        }
    }

    free(ring->items);
    ring->items = NULL;
    ring->head = 0U;
    ring->size = 0U;
    ring->capacity = 0U;
}

static int task_pool_worker(void *context) {
    mano_task_pool_t *pool = context;
    task_pool_sync *sync = pool->sync;

    for (;;) {
        (void)mtx_lock(&sync->mutex);

        while (!pool->stopping && pool->queued.size == 0U) {
            (void)cnd_wait(&sync->wake, &sync->mutex);
        }

        if (pool->stopping) {
            (void)mtx_unlock(&sync->mutex);
            break;
        }

        task_pool_item item;

        (void)task_pool_ring_pop(&pool->queued, &item);
        ++pool->running;
        (void)mtx_unlock(&sync->mutex);

        if (item.work.run != NULL) {
            item.work.run(item.work.context);
        }

        (void)mtx_lock(&sync->mutex);
        --pool->running;
        const bool kept = task_pool_ring_push(&pool->done, item);
        (void)mtx_unlock(&sync->mutex);

        // A finished job the done queue cannot hold has no poller left to
        // claim it, so its discard runs here instead of leaking.
        if (!kept && item.discard.run != NULL) {
            item.discard.run(item.discard.context);
        }
    }

    return 0;
}

mano_status_t mano_task_pool_create(int worker_count, mano_task_pool_t **out) {
    if (out == NULL || worker_count < 1) {
        return MANO_ERR_INVALID;
    }

    mano_task_pool_t *pool = calloc(1U, sizeof(*pool));

    if (pool == NULL) {
        return MANO_ERR_ALLOC;
    }

    pool->sync = calloc(1U, sizeof(*pool->sync));

    if (pool->sync == NULL) {
        free(pool);
        return MANO_ERR_ALLOC;
    }

    if (mtx_init(&pool->sync->mutex, mtx_plain) != thrd_success) {
        free(pool->sync);
        free(pool);
        return MANO_ERR_STATE;
    }

    if (cnd_init(&pool->sync->wake) != thrd_success) {
        mtx_destroy(&pool->sync->mutex);
        free(pool->sync);
        free(pool);
        return MANO_ERR_STATE;
    }

    pool->threads = calloc((size_t)worker_count, sizeof(*pool->threads));

    if (pool->threads == NULL) {
        cnd_destroy(&pool->sync->wake);
        mtx_destroy(&pool->sync->mutex);
        free(pool->sync);
        free(pool);
        return MANO_ERR_ALLOC;
    }

    // A partial start still yields a usable pool; only zero workers fail.
    for (int index = 0; index < worker_count; ++index) {
        if (thrd_create(&pool->threads[pool->thread_count], task_pool_worker,
                        pool) != thrd_success) {
            break;
        }

        ++pool->thread_count;
    }

    if (pool->thread_count == 0) {
        cnd_destroy(&pool->sync->wake);
        mtx_destroy(&pool->sync->mutex);
        free(pool->sync);
        free(pool->threads);
        free(pool);
        return MANO_ERR_STATE;
    }

    *out = pool;
    return MANO_OK;
}

void mano_task_pool_destroy(mano_task_pool_t *pool) {
    if (pool == NULL) {
        return;
    }

    (void)mtx_lock(&pool->sync->mutex);
    pool->stopping = true;
    (void)cnd_broadcast(&pool->sync->wake);
    (void)mtx_unlock(&pool->sync->mutex);

    for (int index = 0; index < pool->thread_count; ++index) {
        (void)thrd_join(pool->threads[index], NULL);
    }

    // Every worker has exited, so both rings belong to this thread alone.
    task_pool_ring_discard_all(&pool->queued);
    task_pool_ring_discard_all(&pool->done);
    free(pool->threads);
    cnd_destroy(&pool->sync->wake);
    mtx_destroy(&pool->sync->mutex);
    free(pool->sync);
    free(pool);
}

mano_status_t mano_task_pool_submit(mano_task_pool_t *pool,
                                    mano_task_pool_job_t work,
                                    mano_task_pool_job_t discard) {
    if (pool == NULL || work.run == NULL) {
        return MANO_ERR_INVALID;
    }

    const task_pool_item item = {.work = work, .discard = discard};

    (void)mtx_lock(&pool->sync->mutex);

    if (pool->stopping) {
        (void)mtx_unlock(&pool->sync->mutex);
        return MANO_ERR_STATE;
    }

    if (!task_pool_ring_push(&pool->queued, item)) {
        (void)mtx_unlock(&pool->sync->mutex);
        return MANO_ERR_ALLOC;
    }

    (void)cnd_signal(&pool->sync->wake);
    (void)mtx_unlock(&pool->sync->mutex);
    return MANO_OK;
}

bool mano_task_pool_poll(mano_task_pool_t *pool) {
    if (pool == NULL) {
        return false;
    }

    task_pool_item item;

    (void)mtx_lock(&pool->sync->mutex);
    const bool collected = task_pool_ring_pop(&pool->done, &item);
    (void)mtx_unlock(&pool->sync->mutex);

    if (!collected) {
        return false;
    }

    if (item.discard.run != NULL) {
        item.discard.run(item.discard.context);
    }

    return true;
}

size_t mano_task_pool_pending(const mano_task_pool_t *pool) {
    if (pool == NULL) {
        return 0U;
    }

    (void)mtx_lock(&pool->sync->mutex);
    const size_t pending = pool->queued.size + pool->running + pool->done.size;
    (void)mtx_unlock(&pool->sync->mutex);
    return pending;
}
