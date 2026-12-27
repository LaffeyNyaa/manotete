#include "manotete/engine/core/task_pool.h"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {
namespace {
/// One queued job together with the handler that runs when the pool is torn
/// down before the job started.
struct task_node {
    task_pool::job work;
    task_pool::job discard;
};

/// One job's two failure lines: the key that carries the exception text and
/// the key kept for anything that is not an exception. Bundled so the pair can
/// never be handed over in the wrong order.
struct guard_keys {
    std::string_view failed;
    std::string_view unknown;
};
} // namespace

struct task_pool::impl {
    static void run_guarded(guard_keys keys, const task_pool::job &job) {
        if (!job) {
            return;
        }

        try {
            job();
        } catch (const std::exception &error) {
            log_error(keys.failed, error.what());
        } catch (...) {
            log_error(keys.unknown);
        }
    }

    static void drain(std::deque<task_node> &nodes, std::size_t *count) {
        for (task_node &node : nodes) {
            impl::run_guarded(
                {
                    .failed = i18n::key::logDiscardedTaskFailed,
                    .unknown = i18n::key::logDiscardedTaskFailedUnknown,
                },
                node.discard);
        }

        nodes.clear();
        *count = 0;
    }

    std::vector<SDL_Thread *> threads;
    SDL_Mutex *mutex = nullptr;
    SDL_Condition *condition = nullptr;
    std::deque<task_node> queue;
    std::deque<task_node> done_queue;
    std::size_t queued = 0;
    std::size_t running = 0;
    std::size_t done = 0;
    bool stopping = false;

    impl() = default;
    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    /// Stopping and joining here, not in the task_pool destructor, is what
    /// makes a constructor that throws after starting some workers safe: the
    /// workers hold a pointer to this impl, so it must join on the way out.
    ~impl() { stop_workers(); }

    void stop_workers() {
        if (mutex != nullptr && condition != nullptr) {
            SDL_LockMutex(mutex);
            stopping = true;
            SDL_BroadcastCondition(condition);
            SDL_UnlockMutex(mutex);
        }

        for (SDL_Thread *thread : threads) {
            SDL_WaitThread(thread, nullptr);
        }

        threads.clear();
    }

    static int SDLCALL worker(void *userdata) {
        impl *state = static_cast<impl *>(userdata);

        SDL_LockMutex(state->mutex);

        for (;;) {
            while (!state->stopping && state->queue.empty()) {
                SDL_WaitCondition(state->condition, state->mutex);
            }

            if (state->stopping) {
                break;
            }

            task_node node = std::move(state->queue.front());
            state->queue.pop_front();

            --state->queued;
            ++state->running;

            SDL_UnlockMutex(state->mutex);

            impl::run_guarded(
                {
                    .failed = i18n::key::logQueuedTaskFailed,
                    .unknown = i18n::key::logQueuedTaskFailedUnknown,
                },
                node.work);

            SDL_LockMutex(state->mutex);

            --state->running;
            state->done_queue.push_back(std::move(node));
            ++state->done;
        }

        SDL_UnlockMutex(state->mutex);
        return 0;
    }
};

task_pool::task_pool(int worker_count) : impl_(std::make_unique<impl>()) {
    worker_count = std::max(worker_count, 1);

    impl_->mutex = SDL_CreateMutex();
    impl_->condition = SDL_CreateCondition();

    if (impl_->mutex == nullptr || impl_->condition == nullptr) {
        const std::string detail = SDL_GetError();

        if (impl_->condition != nullptr) {
            SDL_DestroyCondition(impl_->condition);
            impl_->condition = nullptr;
        }

        if (impl_->mutex != nullptr) {
            SDL_DestroyMutex(impl_->mutex);
            impl_->mutex = nullptr;
        }

        throw std::runtime_error("failed to create task pool: " + detail);
    }

    impl_->threads.reserve(static_cast<std::size_t>(worker_count));

    for (int index = 0; index < worker_count; ++index) {
        SDL_Thread *thread =
            SDL_CreateThread(impl::worker, "manotete_task", impl_.get());

        if (thread == nullptr) {
            break;
        }

        impl_->threads.push_back(thread);
    }

    if (impl_->threads.empty()) {
        const std::string detail = SDL_GetError();

        SDL_DestroyCondition(impl_->condition);
        SDL_DestroyMutex(impl_->mutex);
        impl_->condition = nullptr;
        impl_->mutex = nullptr;

        throw std::runtime_error("failed to start task workers: " + detail);
    }
}

task_pool::~task_pool() {
    // The discard log goes through formatting that can throw in principle, and
    // a destructor never propagates, so the queue teardown stays guarded.
    try {
        impl_->stop_workers();

        SDL_LockMutex(impl_->mutex);
        impl::drain(impl_->queue, &impl_->queued);
        impl::drain(impl_->done_queue, &impl_->done);
        SDL_UnlockMutex(impl_->mutex);
        // The discard guards already logged what failed, and teardown is best
        // effort only; a destructor never propagates.
        // NOLINTNEXTLINE(bugprone-empty-catch)
    } catch (...) {
    }

    SDL_DestroyMutex(impl_->mutex);
    SDL_DestroyCondition(impl_->condition);

    impl_->mutex = nullptr;
    impl_->condition = nullptr;
}

bool task_pool::submit(task_jobs jobs) {
    if (!jobs.work) {
        return false;
    }

    SDL_LockMutex(impl_->mutex);

    if (impl_->stopping) {
        SDL_UnlockMutex(impl_->mutex);
        return false;
    }

    try {
        impl_->queue.push_back(task_node{
            .work = std::move(jobs.work),
            .discard = std::move(jobs.discard),
        });
    } catch (...) {
        SDL_UnlockMutex(impl_->mutex);
        throw;
    }

    ++impl_->queued;
    SDL_SignalCondition(impl_->condition);
    SDL_UnlockMutex(impl_->mutex);
    return true;
}

bool task_pool::poll() {
    task_node node;
    bool collected = false;

    SDL_LockMutex(impl_->mutex);

    if (!impl_->done_queue.empty()) {
        node = std::move(impl_->done_queue.front());
        impl_->done_queue.pop_front();
        --impl_->done;
        collected = true;
    }

    SDL_UnlockMutex(impl_->mutex);
    return collected;
}

std::size_t task_pool::pending() const {
    SDL_LockMutex(impl_->mutex);
    const std::size_t pending = impl_->queued + impl_->running + impl_->done;
    SDL_UnlockMutex(impl_->mutex);
    return pending;
}
} // namespace manotete::engine::core
