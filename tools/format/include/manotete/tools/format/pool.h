#ifndef MANO_TOOLS_FORMAT_POOL_H
#define MANO_TOOLS_FORMAT_POOL_H

#include <stddef.h>

#include "manotete/tools/format/status.h"

/// A fixed-size worker pool; opaque handle owning its threads.
typedef struct mano_pool mano_pool_t;

/// A mutual exclusion primitive shared between pool workers and the caller.
typedef struct mano_pool_mutex mano_pool_mutex_t;

/// Result of creating a pool; ``pool`` is NULL on failure.
typedef struct mano_pool_result_t {
    mano_status_t status;
    mano_pool_t *pool;
} mano_pool_result_t;

/// Number of CPU logical cores, at least one; used to size worker counts.
size_t mano_pool_suggested_workers(void);

/// Create a pool with ``worker_count`` threads (at least one); the count is
/// clamped to a small upper bound because the work is dominated by spawning
/// external processes and file I/O, not CPU.
mano_pool_result_t mano_pool_create(size_t worker_count);

/// Destroy a pool; all submitted work must have completed.
void mano_pool_destroy(mano_pool_t *pool);

/// Run every ``task`` pointer through ``fn`` (in order of submission for the
/// completion guarantee, concurrently otherwise) and block until all are done.
/// If the pool could not start its threads, the tasks run sequentially in the
/// calling thread instead.
mano_status_t mano_pool_run(mano_pool_t *pool, void *const *tasks, size_t count,
                            mano_status_t (*fn)(void *task));

/// Create a mutex; NULL when allocation failed.
mano_pool_mutex_t *mano_pool_mutex_create(void);

/// Destroy a mutex.
void mano_pool_mutex_destroy(mano_pool_mutex_t *mutex);

void mano_pool_mutex_lock(mano_pool_mutex_t *mutex);

void mano_pool_mutex_unlock(mano_pool_mutex_t *mutex);

#endif // MANO_TOOLS_FORMAT_POOL_H
