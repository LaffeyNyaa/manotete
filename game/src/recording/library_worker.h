#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"

#include "mano/game/recording/library.h"

namespace mano::game::recording {

/** Owns the text of `key`, for messages that outlive the lookup. */
inline std::string localized(std::string_view key) {
    return std::string(engine::i18n::tr(key));
}

/** How a worker scan treats a finished recording: `Full` also checks that its
    journal parses and marks the entry unplayable when it does not, while
    `Retention` only needs the start time and the size for pruning. */
enum class scan_mode { Full = 0, Retention };

/** Scans the recordings root; a directory an interrupted session left behind
    is finalized on the way. */
std::vector<recording_info> scan_root(const std::string &root,
                                      scan_mode mode = scan_mode::Full);

/** Deletes finished recordings shorter than three minutes, leaving the
    protected directories alone. */
void prune_short_recordings(
    const std::string &root,
    const std::vector<std::string> &protected_directories);

/** The kinds of work one library worker lane runs, in queue order. */
enum class operation_kind { Scan, Rename, Remove, Import, Export, PruneShort };

/** One library operation, produced on the main thread and run on a worker. */
struct mutation_job {
    operation_kind type = operation_kind::Rename;
    std::atomic<bool> finished{false};
    std::string directory;
    std::string name;
    std::string target;
    std::vector<std::string> protected_directories;
    bool ok = false;
    bool refreshed = false;
    std::string error;
    std::vector<recording_info> entries;
};

/** The localized message shown when `type` failed without a more specific one.
 */
std::string fallback_message(operation_kind type);

/** Runs one mutation, then replaces `job.entries` with a fresh scan. */
void run_mutation(const std::string &root, mutation_job &job);

} // namespace mano::game::recording
