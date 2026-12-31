#include "manotete/tools/format/pool.h"

#include <stdbool.h>
#include <stdlib.h>
#include <threads.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

// The work unit here is one external process invocation or one file's blank
// pass, both far from CPU-bound, so a small pool saturates before the machine.
static const size_t MANO_POOL_MAX_WORKERS = 16U;

size_t mano_pool_suggested_workers(void) {
#if defined(_WIN32)
    SYSTEM_INFO info;
    GetNativeSystemInfo(&info);
    return info.dwNumberOfProcessors ? info.dwNumberOfProcessors : 1U;
#else
    long online = sysconf(_SC_NPROCESSORS_ONLN);
    return online > 0 ? (size_t)online : 1U;
#endif
}

struct mano_pool {
    mtx_t lock;
    cnd_t work_ready;
    cnd_t all_done;
    void *const *tasks;
    size_t task_count;
    size_t next_task;
    size_t remaining;
    mano_status_t (*fn)(void *task);
    bool shutdown;
    bool ready;
    thrd_t *threads;
    size_t thread_count;
};

struct mano_pool_mutex {
    mtx_t lock;
};

// The worker takes the next queued task, or waits when none is left; the main
// thread waits on ``all_done`` until ``remaining`` reaches zero. An error stops
// further task consumption by draining the queue.
static int pool_worker(void *argument) {
    mano_pool_t *pool = argument;

    mtx_lock(&pool->lock);

    for (;;) {
        while (pool->next_task == pool->task_count && !pool->shutdown) {
            cnd_wait(&pool->work_ready, &pool->lock);
        }

        if (pool->shutdown && pool->next_task == pool->task_count) {
            break;
        }

        void *task = pool->tasks[pool->next_task++];
        mano_status_t (*fn)(void *) = pool->fn;

        mtx_unlock(&pool->lock);

        mano_status_t status = fn(task);

        mtx_lock(&pool->lock);

        if (status != MANO_OK && pool->remaining > 0U) {
            pool->next_task = pool->task_count;
        }

        pool->remaining--;

        if (pool->remaining == 0U) {
            cnd_signal(&pool->all_done);
        }
    }

    mtx_unlock(&pool->lock);

    return 0;
}

mano_pool_result_t mano_pool_create(size_t worker_count) {
    mano_pool_result_t result;
    result.status = MANO_OK;
    result.pool = NULL;

    if (worker_count == 0U) {
        worker_count = 1U;
    } else if (worker_count > MANO_POOL_MAX_WORKERS) {
        worker_count = MANO_POOL_MAX_WORKERS;
    }

    mano_pool_t *pool = calloc(1U, sizeof(mano_pool_t));

    if (!pool) {
        result.status = MANO_ERROR_OUT_OF_MEMORY;
        return result;
    }

    result.pool = pool;
    pool->threads = malloc(worker_count * sizeof(*pool->threads));

    if (!pool->threads) {
        result.status = MANO_ERROR_OUT_OF_MEMORY;
        return result;
    }

    if (mtx_init(&pool->lock, mtx_plain) != thrd_success ||
        cnd_init(&pool->work_ready) != thrd_success ||
        cnd_init(&pool->all_done) != thrd_success) {
        result.status = MANO_ERROR_IO;
        return result;
    }

    pool->ready = true;

    for (size_t index = 0; index < worker_count; index++) {
        if (thrd_create(&pool->threads[pool->thread_count], pool_worker,
                        pool) != thrd_success) {
            break;
        }

        pool->thread_count++;
    }

    return result;
}

void mano_pool_destroy(mano_pool_t *pool) {
    if (!pool) {
        return;
    }

    if (pool->ready) {
        mtx_lock(&pool->lock);
        pool->shutdown = true;
        cnd_broadcast(&pool->work_ready);
        mtx_unlock(&pool->lock);

        for (size_t index = 0; index < pool->thread_count; index++) {
            thrd_join(pool->threads[index], NULL);
        }

        cnd_destroy(&pool->all_done);
        cnd_destroy(&pool->work_ready);
        mtx_destroy(&pool->lock);
    }

    free(pool->threads);
    free(pool);
}

mano_status_t mano_pool_run(mano_pool_t *pool, void *const *tasks, size_t count,
                            mano_status_t (*fn)(void *task)) {
    if (count == 0U) {
        return MANO_OK;
    }

    if (pool->thread_count == 0U) {
        // No worker could start: run the tasks in the calling thread.
        for (size_t index = 0; index < count; index++) {
            mano_status_t status = fn(tasks[index]);

            if (status != MANO_OK) {
                return status;
            }
        }

        return MANO_OK;
    }

    mtx_lock(&pool->lock);

    pool->tasks = tasks;
    pool->task_count = count;
    pool->next_task = 0U;
    pool->remaining = count;
    pool->fn = fn;

    cnd_broadcast(&pool->work_ready);

    while (pool->remaining > 0U) {
        cnd_wait(&pool->all_done, &pool->lock);
    }

    bool drained = pool->next_task == pool->task_count;

    mtx_unlock(&pool->lock);

    return drained ? MANO_OK : MANO_ERROR_EXTERNAL;
}

mano_pool_mutex_t *mano_pool_mutex_create(void) {
    mano_pool_mutex_t *mutex = malloc(sizeof(*mutex));

    if (!mutex) {
        return NULL;
    }

    if (mtx_init(&mutex->lock, mtx_plain) != thrd_success) {
        free(mutex);
        return NULL;
    }

    return mutex;
}

void mano_pool_mutex_destroy(mano_pool_mutex_t *mutex) {
    if (!mutex) {
        return;
    }

    mtx_destroy(&mutex->lock);
    free(mutex);
}

void mano_pool_mutex_lock(mano_pool_mutex_t *mutex) { mtx_lock(&mutex->lock); }

void mano_pool_mutex_unlock(mano_pool_mutex_t *mutex) {
    mtx_unlock(&mutex->lock);
}
