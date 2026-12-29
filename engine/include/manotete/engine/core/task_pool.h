#ifndef MANO_ENGINE_CORE_TASK_POOL_H
#define MANO_ENGINE_CORE_TASK_POOL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

/// One callback and the context it receives. `run` is required for work;
/// `context` is borrowed for the whole lifetime of the job and is never
/// dereferenced by the pool itself.
typedef struct mano_task_pool_job {
    void (*run)(void *context);
    void *context;
} mano_task_pool_job_t;

/// A fixed set of worker threads draining a shared job queue. The handle is
/// opaque; the queue, workers and counters are owned by the instance.
typedef struct mano_task_pool mano_task_pool_t;

/// Creates a pool and starts its workers. `worker_count` must be at least 1.
/// @param out Receives the new handle on success; left untouched otherwise.
/// @return OK, ERR_INVALID when `out` is NULL or `worker_count` is below 1,
/// ERR_ALLOC when memory runs out, or ERR_STATE when no worker starts.
mano_status_t mano_task_pool_create(int worker_count, mano_task_pool_t **out);

/// Stops the pool, joins every worker and releases the handle. Queued jobs
/// and finished jobs nobody polled have their `discard` callback run before
/// the memory is freed. NULL is a no-op.
void mano_task_pool_destroy(mano_task_pool_t *pool);

/// Queues one job. Both callback pairs are taken by value, so the caller keeps
/// no ownership: `work` runs on a worker, and `discard` runs once the job is
/// polled or dropped at shutdown. `work.run` must not be NULL; `discard.run`
/// may be NULL when there is nothing to release.
/// @return OK, ERR_INVALID when `pool` or `work.run` is NULL, ERR_STATE once
/// the pool is stopping, or ERR_ALLOC when the queue cannot grow.
mano_status_t mano_task_pool_submit(mano_task_pool_t *pool,
                                    mano_task_pool_job_t work,
                                    mano_task_pool_job_t discard);

/// Pops one finished job and runs its `discard` callback. The pool never names
/// the job, so a caller waiting for one specific job carries its own
/// completion flag and treats this only as cleanup.
/// @return True when a finished job was collected, false when none is waiting
/// or `pool` is NULL.
bool mano_task_pool_poll(mano_task_pool_t *pool);

/// @return Queued, running and finished-but-uncollected jobs together; 0 when
/// `pool` is NULL.
size_t mano_task_pool_pending(const mano_task_pool_t *pool);

#endif // MANO_ENGINE_CORE_TASK_POOL_H
