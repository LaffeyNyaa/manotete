#ifndef MANOTETE_ENGINE_CORE_BACKGROUND_TASK_SET_H
#define MANOTETE_ENGINE_CORE_BACKGROUND_TASK_SET_H

#include <cstddef>
#include <functional>
#include <memory>

namespace manotete::engine::core {
/** A set of joinable threads an owner starts for one-off background jobs. The
    owner keeps the work off the main thread but still has a deterministic place
    to close the threads: reap joins and frees the workers that already
    finished, and the destructor joins every worker still in flight, so nothing
    touches the owner's state after it is destroyed. Holding a member of this
    type instead of detaching a thread is what makes that teardown point
    explicit; only join_all and the destructor wait for a running job.

    This is not `task_pool`: a decode or a stream pump may run for the whole
    life of a track, and a job that blocks that long must not hold one of a
    pool's shared workers. */
class background_task_set {
  public:
    using job = std::function<void()>;

    background_task_set();

    ~background_task_set();

    background_task_set(const background_task_set &) = delete;
    background_task_set &operator=(const background_task_set &) = delete;
    background_task_set(background_task_set &&) = delete;
    background_task_set &operator=(background_task_set &&) = delete;

    /** Starts `work` on its own thread; returns false when the thread cannot be
        created, in which case `work` never runs. */
    bool start(job work);

    /** Joins and frees every worker that already finished without waiting for
        one still running, which is the cleanup a per-frame owner needs. */
    void reap();

    /** Joins every worker still in flight, blocking until each job returns. The
        destructor calls it, so an owner destroys the state its jobs reach only
        after this point. */
    void join_all();

    /** The number of workers neither reaped nor joined yet. */
    [[nodiscard]] std::size_t size() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_BACKGROUND_TASK_SET_H
