#include "manotete/engine/core/background_task_set.h"

#include <atomic>
#include <cstddef>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {
namespace {
/// Publishes that a job returned, so a later reap can join its thread without
/// blocking on a job still running.
struct worker_mark {
    std::atomic<bool> finished{false};
};
} // namespace

struct background_task_set::impl {
    struct entry {
        std::thread thread;
        std::shared_ptr<worker_mark> mark;
    };

    mutable std::mutex guard;
    std::vector<entry> entries;
};

background_task_set::background_task_set() : impl_(std::make_unique<impl>()) {}

background_task_set::~background_task_set() { join_all(); }

bool background_task_set::start(job work) {
    if (!work) {
        return false;
    }

    auto mark = std::make_shared<worker_mark>();

    const std::scoped_lock lock(impl_->guard);

    try {
        impl_->entries.reserve(impl_->entries.size() + 1U);
    } catch (...) {
        return false;
    }

    impl_->entries.emplace_back();

    impl::entry &item = impl_->entries.back();

    item.mark = mark;

    std::thread worker;

    try {
        /// @throws std::system_error on failure.
        worker = std::thread([mark, work = std::move(work)] {
            // The job's own failure must not end the process, so it is reported
            // here and the completion below is still published; an unreported
            // throw would escape the thread and abort at once.
            try {
                work();
            } catch (const std::exception &error) {
                log_warning(i18n::key::logUnexpectedError, error.what());
            } catch (...) {
                log_warning(i18n::key::logUnexpectedErrorUnknown);
            }

            mark->finished.store(true, std::memory_order_release);
        });
    } catch (...) {
        impl_->entries.pop_back();
        return false;
    }

    item.thread = std::move(worker);

    return true;
}

void background_task_set::reap() {
    std::vector<impl::entry> finished;

    {
        const std::scoped_lock lock(impl_->guard);

        std::size_t kept = 0;

        for (std::size_t index = 0; index < impl_->entries.size(); ++index) {
            impl::entry &item = impl_->entries.at(index);

            if (item.mark != nullptr &&
                item.mark->finished.load(std::memory_order_acquire)) {
                finished.push_back(std::move(item));
                continue;
            }

            if (kept != index) {
                impl_->entries.at(kept) = std::move(item);
            }

            ++kept;
        }

        impl_->entries.erase(impl_->entries.begin() +
                                 static_cast<std::ptrdiff_t>(kept),
                             impl_->entries.end());
    }

    for (impl::entry &item : finished) {
        if (item.thread.joinable()) {
            item.thread.join();
        }
    }
}

void background_task_set::join_all() {
    std::vector<impl::entry> pending;

    {
        const std::scoped_lock lock(impl_->guard);
        pending.swap(impl_->entries);
    }

    for (impl::entry &item : pending) {
        if (item.thread.joinable()) {
            item.thread.join();
        }
    }
}

std::size_t background_task_set::size() const {
    const std::scoped_lock lock(impl_->guard);
    return impl_->entries.size();
}
} // namespace manotete::engine::core
