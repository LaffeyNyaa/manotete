#ifndef MANOTETE_GAME_RECORDING_LIBRARY_WORKER_H
#define MANOTETE_GAME_RECORDING_LIBRARY_WORKER_H

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "manotete/game/recording/library.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::recording {
/** Lists the recordings under the root from their manifests alone: a finished
    recording's journal is never read and no directory size is measured, so the
    scan cost grows only with the number of recordings, not with how much data
    they hold. A directory an interrupted session left behind is still finalized
    on the way, which needs its journal. */
std::vector<recording_info> scan_root(const std::string &root);

/** Deletes finished recordings shorter than three minutes, leaving the
    protected directories alone. */
void prune_short_recordings(
    const std::string &root,
    const std::vector<std::string> &protected_directories);

/** The kinds of work one library worker lane runs, in queue order. */
enum class operation_kind : std::uint8_t {
    Scan,
    Rename,
    Remove,
    Import,
    Export,
    PruneShort,
};

/** One library operation, produced on the main thread and run on a worker. */
struct mutation_job {
    operation_kind type = operation_kind::Rename;
    std::atomic<bool> finished{false};

    /** The library root travels with the job so the worker never reads the
        manager's live state, and so the closure that runs the job stays
       copyable without allocating. */
    std::string root;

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
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_LIBRARY_WORKER_H
