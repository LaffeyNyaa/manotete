#include <algorithm>
#include <atomic>
#include <cstddef>
#include <deque>
#include <exception>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/recording/library_worker.h"

namespace manotete::game::recording {
namespace {
namespace keys = engine::i18n::key;

bool entries_differ(const std::vector<recording_info> &left,
                    const std::vector<recording_info> &right) {
    return !std::ranges::equal(
        left, right,
        [](const recording_info &before, const recording_info &after) {
            return before.directory == after.directory &&
                   before.name == after.name &&
                   before.playable == after.playable &&
                   before.error == after.error &&
                   before.meta.start_ms == after.meta.start_ms &&
                   before.meta.recovered == after.meta.recovered;
        });
}
} // namespace

struct library::impl {
    struct scan_job {
        std::atomic<bool> finished{false};
        bool ok = true;
        std::string root;
        std::vector<recording_info> entries;
    };

    struct queued_operation {
        operation_kind kind = operation_kind::Scan;
        std::string directory;
        std::string name;
        std::string target;
        std::vector<std::string> protected_directories;
    };

    std::string root;
    engine::core::task_pool *workers = nullptr;
    std::vector<recording_info> entries;
    std::deque<queued_operation> queue;
    std::deque<library_result> results;
    std::shared_ptr<scan_job> active_scan;
    std::shared_ptr<mutation_job> active_mutation;
    bool in_flight = false;
    bool scan_pending = false;
    bool changed = false;

    void push_result(bool ok, std::string message) {
        library_result result;
        result.ready = true;
        result.ok = ok;
        result.message = std::move(message);
        results.push_back(std::move(result));
    }

    void enqueue(operation_kind kind, std::size_t index, std::string target) {
        queued_operation operation;
        operation.kind = kind;

        if (kind != operation_kind::Import) {
            if (index >= entries.size()) {
                push_result(false, localized(keys::recordingErrorOpen));
                return;
            }

            operation.directory = entries.at(index).directory;
            operation.name = entries.at(index).name;
        }

        operation.target = std::move(target);
        queue.push_back(std::move(operation));
        start_next();
    }

    void queue_refresh() {
        if (scan_pending) {
            return;
        }

        scan_pending = true;

        queued_operation operation;
        operation.kind = operation_kind::Scan;
        queue.push_back(std::move(operation));

        start_next();
    }

    void queue_prune_short(std::vector<std::string> protected_directories) {
        queued_operation operation;
        operation.kind = operation_kind::PruneShort;
        operation.protected_directories = std::move(protected_directories);
        queue.push_back(std::move(operation));

        start_next();
    }

    template <typename job_type>
    bool submit_job(const std::shared_ptr<job_type> &job,
                    engine::core::task_pool::job work) {
        return workers->submit({
            std::move(work),
            [job] { job->finished.store(true, std::memory_order_release); },
        });
    }

    bool submit_scan() {
        auto job = std::make_shared<scan_job>();
        active_scan = job;
        in_flight = true;
        scan_pending = true;

        job->root = root;

        const bool submitted = submit_job(job, [job] {
            try {
                job->entries = library_ops::scan_root(job->root);
            } catch (const std::exception &error) {
                job->ok = false;

                engine::core::log_warning(keys::logRecordingFailed,
                                          error.what());
            } catch (...) {
                job->ok = false;
                engine::core::log_warning(keys::logUnexpectedErrorUnknown);
            }

            job->finished.store(true, std::memory_order_release);
        });

        if (!submitted) {
            active_scan.reset();
            in_flight = false;
            scan_pending = false;
        }

        return submitted;
    }

    bool submit_mutation(queued_operation operation) {
        auto job = std::make_shared<mutation_job>();
        job->type = operation.kind;
        job->directory = std::move(operation.directory);
        job->name = std::move(operation.name);
        job->target = std::move(operation.target);
        job->protected_directories = std::move(operation.protected_directories);
        active_mutation = job;
        in_flight = true;

        job->root = root;

        const bool submitted = submit_job(job, [job] {
            try {
                library_ops::run_mutation(job->root, *job);
            } catch (const std::exception &error) {
                job->ok = false;
                job->error = fallback_message(job->type);

                engine::core::log_warning(keys::logRecordingFailed,
                                          error.what());
            } catch (...) {
                job->ok = false;
                engine::core::log_warning(keys::logUnexpectedErrorUnknown);
            }

            job->finished.store(true, std::memory_order_release);
        });

        if (!submitted) {
            active_mutation.reset();
            in_flight = false;
            push_result(false, fallback_message(job->type));
        }

        return submitted;
    }

    void start_next() {
        while (!in_flight && !queue.empty()) {
            queued_operation operation = std::move(queue.front());
            queue.pop_front();

            const bool scan = operation.kind == operation_kind::Scan;

            const bool submitted =
                scan ? submit_scan() : submit_mutation(std::move(operation));

            if (submitted) {
                return;
            }
        }
    }

    void collect() {
        if (active_scan) {
            if (!active_scan->finished.load(std::memory_order_acquire)) {
                return;
            }

            workers->poll();

            if (active_scan->ok) {
                std::vector<recording_info> next =
                    std::move(active_scan->entries);

                if (!changed && entries_differ(entries, next)) {
                    changed = true;
                }

                entries = std::move(next);
            }

            active_scan.reset();
            in_flight = false;
            scan_pending = false;
            start_next();
            return;
        }

        if (!active_mutation ||
            !active_mutation->finished.load(std::memory_order_acquire)) {
            return;
        }

        workers->poll();

        if (active_mutation->refreshed) {
            std::vector<recording_info> next =
                std::move(active_mutation->entries);

            if (!changed && entries_differ(entries, next)) {
                changed = true;
            }

            entries = std::move(next);
        }

        if (active_mutation->type != operation_kind::PruneShort) {
            const bool ok = active_mutation->ok;

            std::string message;

            if (!ok) {
                message = active_mutation->error.empty()
                              ? fallback_message(active_mutation->type)
                              : std::move(active_mutation->error);
            }

            push_result(ok, std::move(message));
        }

        active_mutation.reset();
        in_flight = false;
        start_next();
    }
};

library::library(std::string root, engine::core::task_pool &workers)
    : impl_(std::make_unique<impl>()) {
    impl_->root = std::move(root);
    impl_->workers = &workers;
}

library::~library() = default;

void library::refresh() { impl_->queue_refresh(); }

void library::rename(std::size_t index, const std::string &new_name) {
    impl_->enqueue(operation_kind::Rename, index, new_name);
}

void library::remove(std::size_t index) {
    impl_->enqueue(operation_kind::Remove, index, {});
}

void library::import_package(const std::string &source) {
    impl_->enqueue(operation_kind::Import, 0, source);
}

void library::export_package(std::size_t index,
                             const std::string &destination) {
    impl_->enqueue(operation_kind::Export, index, destination);
}

void library::prune_short(std::vector<std::string> protected_directories) {
    impl_->queue_prune_short(std::move(protected_directories));
}

void library::update() {
    if (!impl_->in_flight) {
        impl_->start_next();
        return;
    }

    impl_->collect();
}

bool library::busy() const { return impl_->in_flight || !impl_->queue.empty(); }

bool library::scanning() const { return impl_->scan_pending; }

const std::vector<recording_info> &library::entries() const {
    return impl_->entries;
}

bool library::consume_changed() {
    if (!impl_->changed) {
        return false;
    }

    impl_->changed = false;
    return true;
}

library_result library::take_result() {
    if (impl_->results.empty()) {
        return {};
    }

    library_result result = std::move(impl_->results.front());
    impl_->results.pop_front();
    return result;
}
} // namespace manotete::game::recording
