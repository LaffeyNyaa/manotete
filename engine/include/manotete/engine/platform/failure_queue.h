#ifndef MANOTETE_ENGINE_PLATFORM_FAILURE_QUEUE_H
#define MANOTETE_ENGINE_PLATFORM_FAILURE_QUEUE_H

#include <memory>
#include <optional>
#include <string>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::platform::file {
/** The queue of failures waiting for the game's error dialog. It is one
    process-wide object because a write can fail on any thread while the dialog
    drains the queue from the frame loop. */
class failure_queue {
  public:
    static failure_queue &instance();

    failure_queue(const failure_queue &) = delete;
    failure_queue &operator=(const failure_queue &) = delete;
    failure_queue(failure_queue &&) = delete;
    failure_queue &operator=(failure_queue &&) = delete;

    ~failure_queue();

    /** Queues one failure and logs it; doing both here keeps the reason the
       game shows identical to the one it records. Only the newest few are kept.
     */
    void report(file_operation operation, const std::string &path,
                const std::string &detail);

    /** The oldest queued failure, or nothing when none waits. */
    std::optional<file_failure> take();

  private:
    failure_queue();

    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Records a failure found by a writer that cannot use this module's file
    helpers, such as the ZIP archive writer: logs the localized error and
    queues it for the game's error dialog. */
void record_failure(file_operation operation, const std::string &path,
                    const std::string &detail);
} // namespace manotete::engine::platform::file

#endif // MANOTETE_ENGINE_PLATFORM_FAILURE_QUEUE_H
