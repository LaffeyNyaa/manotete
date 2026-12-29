#ifndef MANO_ENGINE_CORE_BACKGROUND_TASK_SET_H
#define MANO_ENGINE_CORE_BACKGROUND_TASK_SET_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// One callback and the context it receives. `run` is required; `context` is
/// borrowed for the whole lifetime of the job and is never dereferenced by
/// the set itself.
typedef struct mano_background_task {
    void (*run)(void *context);
    void *context;
} mano_background_task_t;

/// A set of joinable threads an owner starts for one-off background jobs. The
/// owner keeps the work off the main thread but still has a deterministic
/// place to close the threads: reap joins and frees the workers that already
/// finished, and destroy joins every worker still in flight, so nothing
/// touches the owner's state after it is gone.
typedef struct mano_background_task_set mano_background_task_set_t;

/// Creates an empty set.
/// @param out Receives the new handle on success; left untouched otherwise.
/// @return OK or ERR_ALLOC when memory runs out; ERR_INVALID when `out` is
/// NULL, or ERR_STATE when the lock cannot be created.
mano_status_t mano_background_task_set_create(mano_background_task_set_t **out);

/// Joins every worker still in flight and releases the set. NULL is a no-op.
void mano_background_task_set_destroy(mano_background_task_set_t *set);

/// Starts `job` on its own thread. The job is taken by value and runs without
/// any further reference from the set until its thread is reaped or joined.
/// @return OK, ERR_INVALID when `set` or `job.run` is NULL, or ERR_STATE when
/// the thread cannot be created, in which case the job never runs.
mano_status_t mano_background_task_set_start(mano_background_task_set_t *set,
                                             mano_background_task_t job);

/// Joins and frees every worker that already finished without waiting for one
/// still running, which is the cleanup a per-frame owner needs.
void mano_background_task_set_reap(mano_background_task_set_t *set);

/// Joins every worker still in flight, blocking until each job returns.
void mano_background_task_set_join_all(mano_background_task_set_t *set);

/// @return Number of tracked workers, both running and finished but not yet
/// reaped; 0 when `set` is NULL.
size_t mano_background_task_set_size(const mano_background_task_set_t *set);

#endif // MANO_ENGINE_CORE_BACKGROUND_TASK_SET_H
