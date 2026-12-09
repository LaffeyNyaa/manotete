#include "manotete/engine/core/task.h"

#include <stdexcept>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {

namespace {

struct task_node {
    task_pool::job work;
    task_pool::job discard;
    task_node *next = nullptr;
};

void run_guarded(std::string_view stage_key, std::string_view unknown_key,
                 const task_pool::job &job) {
    if (!job) {
        return;
    }

    try {
        job();
    } catch (const std::exception &error) {
        log_error(stage_key, error.what());
    } catch (...) {
        log_error(unknown_key);
    }
}

} // namespace

struct task_pool::impl {
    std::vector<SDL_Thread *> threads;
    SDL_Mutex *mutex = nullptr;
    SDL_Condition *condition = nullptr;
    task_node *queue_head = nullptr;
    task_node *queue_tail = nullptr;
    task_node *done_head = nullptr;
    task_node *done_tail = nullptr;
    std::size_t queued = 0;
    std::size_t running = 0;
    std::size_t done = 0;
    bool stopping = false;

    static int SDLCALL worker(void *userdata) {
        impl *state = static_cast<impl *>(userdata);

        SDL_LockMutex(state->mutex);

        for (;;) {
            while (!state->stopping && state->queue_head == nullptr) {
                SDL_WaitCondition(state->condition, state->mutex);
            }

            if (state->stopping) {
                break;
            }

            task_node *node = state->queue_head;
            state->queue_head = node->next;

            if (state->queue_head == nullptr) {
                state->queue_tail = nullptr;
            }

            --state->queued;
            ++state->running;

            SDL_UnlockMutex(state->mutex);

            run_guarded(i18n::key::logQueuedTaskFailed,
                        i18n::key::logQueuedTaskFailedUnknown, node->work);

            SDL_LockMutex(state->mutex);

            --state->running;
            node->next = nullptr;

            if (state->done_tail != nullptr) {
                state->done_tail->next = node;
            } else {
                state->done_head = node;
            }

            state->done_tail = node;
            ++state->done;
        }

        SDL_UnlockMutex(state->mutex);
        return 0;
    }
};

namespace {

void drain(task_node **head, task_node **tail, std::size_t *count) {
    task_node *node = *head;

    while (node != nullptr) {
        task_node *next = node->next;

        run_guarded(i18n::key::logDiscardedTaskFailed,
                    i18n::key::logDiscardedTaskFailedUnknown, node->discard);

        delete node;
        node = next;
    }

    *head = nullptr;
    *tail = nullptr;
    *count = 0;
}

} // namespace

task_pool::task_pool(int worker_count) : impl_(std::make_unique<impl>()) {
    if (worker_count < 1) {
        worker_count = 1;
    }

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
    if (impl_->mutex != nullptr && impl_->condition != nullptr) {
        SDL_LockMutex(impl_->mutex);
        impl_->stopping = true;
        SDL_BroadcastCondition(impl_->condition);
        SDL_UnlockMutex(impl_->mutex);
    }

    for (SDL_Thread *thread : impl_->threads) {
        SDL_WaitThread(thread, nullptr);
    }

    SDL_LockMutex(impl_->mutex);
    drain(&impl_->queue_head, &impl_->queue_tail, &impl_->queued);
    drain(&impl_->done_head, &impl_->done_tail, &impl_->done);
    SDL_UnlockMutex(impl_->mutex);

    SDL_DestroyMutex(impl_->mutex);
    SDL_DestroyCondition(impl_->condition);
}

bool task_pool::submit(job work, job discard) {
    if (!work) {
        return false;
    }

    auto *node = new task_node{std::move(work), std::move(discard), nullptr};

    SDL_LockMutex(impl_->mutex);

    if (impl_->stopping) {
        SDL_UnlockMutex(impl_->mutex);
        delete node;
        return false;
    }

    if (impl_->queue_tail != nullptr) {
        impl_->queue_tail->next = node;
    } else {
        impl_->queue_head = node;
    }

    impl_->queue_tail = node;
    ++impl_->queued;
    SDL_SignalCondition(impl_->condition);
    SDL_UnlockMutex(impl_->mutex);
    return true;
}

bool task_pool::poll() {
    SDL_LockMutex(impl_->mutex);
    task_node *node = impl_->done_head;

    if (node != nullptr) {
        impl_->done_head = node->next;

        if (impl_->done_head == nullptr) {
            impl_->done_tail = nullptr;
        }

        --impl_->done;
    }

    SDL_UnlockMutex(impl_->mutex);

    if (node == nullptr) {
        return false;
    }

    delete node;
    return true;
}

std::size_t task_pool::pending() const {
    SDL_LockMutex(impl_->mutex);
    const std::size_t pending = impl_->queued + impl_->running + impl_->done;
    SDL_UnlockMutex(impl_->mutex);
    return pending;
}

} // namespace manotete::engine::core
