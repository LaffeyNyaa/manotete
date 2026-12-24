#ifndef MANOTETE_ENGINE_CORE_TASK_POOL_H
#define MANOTETE_ENGINE_CORE_TASK_POOL_H

#include <cstddef>
#include <functional>
#include <memory>

namespace manotete::engine::core {
/// A pool of worker threads for fire-and-forget background jobs.
class task_pool {
  public:
    using job = std::function<void()>;

    /// The job to run paired with the one that frees its side effects if it is
    /// never collected. Bundling them is the point: swapping the two leaves a
    /// cleanup runnable as work, which still "succeeds" while the real job only
    /// tears down. Passed by value so the queue claims both callables.
    struct task_jobs {
        job work;
        job discard;
    };

    /// @throws std::runtime_error when no worker can be started.
    /// @throws std::bad_alloc on failure.
    explicit task_pool(int worker_count);

    /// Signals shutdown, joins the workers and discards remaining jobs.
    ~task_pool();

    task_pool(const task_pool &) = delete;
    task_pool &operator=(const task_pool &) = delete;
    task_pool(task_pool &&) = delete;
    task_pool &operator=(task_pool &&) = delete;

    /// Queues a job. When the job is queued or finished but never collected by
    /// poll, discard runs instead at shutdown.
    /// @return False when the pool cannot queue the job.
    /// @throws std::bad_alloc when a container or string grows.
    bool submit(task_jobs jobs);

    /// Frees one finished job and tells nothing more than that some job
    /// finished: the pool never names it, so a caller waiting for one specific
    /// job carries its own completion flag and treats this only as cleanup. A
    /// pool shared by several subsystems therefore cannot signal any of them,
    /// and a full drain frees every finished job while answering nothing.
    /// @return True when a finished job was freed.
    bool poll();

    [[nodiscard]] std::size_t pending() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_TASK_POOL_H
