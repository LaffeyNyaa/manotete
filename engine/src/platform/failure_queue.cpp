#include "manotete/engine/platform/failure_queue.h"

#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::platform::file {
namespace {
constexpr std::size_t max_recorded_failures = 8;
} // namespace

struct failure_queue::impl {
    std::mutex mutex;
    std::deque<file_failure> failures;
};

failure_queue::failure_queue() : impl_(std::make_unique<impl>()) {}

failure_queue::~failure_queue() = default;

failure_queue &failure_queue::instance() {
    static failure_queue queue;
    return queue;
}

void failure_queue::report(file_operation operation, const std::string &path,
                           const std::string &detail) {
    {
        const std::scoped_lock lock(impl_->mutex);

        if (impl_->failures.size() >= max_recorded_failures) {
            impl_->failures.pop_front();
        }

        impl_->failures.push_back(file_failure{
            .operation = operation,
            .path = path,
            .detail = detail,
        });
    }

    switch (operation) {
    case file_operation::Write:
        core::log_error(i18n::key::logFileWriteFailed, path, detail);

        break;
    case file_operation::Remove:
        core::log_error(i18n::key::logFileRemoveFailed, path, detail);

        break;
    case file_operation::MakeDir:
        core::log_error(i18n::key::logFileMkdirFailed, path, detail);

        break;
    case file_operation::Copy:
        core::log_error(i18n::key::logFileCopyFailed, path, detail);

        break;
    }
}

std::optional<file_failure> failure_queue::take() {
    const std::scoped_lock lock(impl_->mutex);

    if (impl_->failures.empty()) {
        return std::nullopt;
    }

    file_failure failure = std::move(impl_->failures.front());
    impl_->failures.pop_front();
    return failure;
}

void failure_queue::record_failure(file_operation operation,
                                   const std::string &path,
                                   const std::string &detail) {
    failure_queue::instance().report(operation, path, detail);
}

std::optional<file_failure> failure_queue::take_failure() {
    return failure_queue::instance().take();
}
} // namespace manotete::engine::platform::file
