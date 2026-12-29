#ifndef MANO_GAME_RECORDING_LIBRARY_WORKER_H
#define MANO_GAME_RECORDING_LIBRARY_WORKER_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/library_types.h"
#include "manotete/game/recording/recording_text_types.h"

/// One library operation, produced on the main thread and run on a worker.
typedef struct mano_mutation_job {
    mano_operation_kind_t type;
    atomic_bool finished;

    char *root;
    char *directory;
    char *name;
    char *target;
    mano_recording_text_list_t protected_directories;
    bool ok;
    bool refreshed;
    char *error;
    mano_recording_info_list_t entries;
} mano_mutation_job_t;

/// Initializes an empty job.
void mano_mutation_job_init(mano_mutation_job_t *job);

/// Releases every owned text and list of `job` and resets it.
void mano_mutation_job_destroy(mano_mutation_job_t *job);

/// Lists the recordings under the root from their manifests alone: a finished
/// recording's journal is never read and no directory size is measured. A
/// directory an interrupted session left behind is still finalized on the way.
mano_recording_info_list_t mano_library_ops_scan_root(const char *root,
                                                      size_t root_size);

/// Runs one mutation, then replaces `job.entries` with a fresh scan.
void mano_library_ops_run_mutation(const char *root, size_t root_size,
                                   mano_mutation_job_t *job);

/// Deletes finished recordings shorter than three minutes, leaving the
/// protected directories alone.
void mano_prune_short_recordings(
    const char *root, size_t root_size,
    const mano_recording_text_list_t *protected_directories);

/// Prunes the recordings root to the count and size limits, always keeping the
/// newest recording and never removing `keep_directory`. Runs on a worker.
void mano_prune_recordings(const char *root, size_t root_size,
                           const char *keep_directory,
                           size_t keep_directory_size);

/// The localized message shown when `type` failed without a more specific one.
/// @return Owned NUL-terminated text, which the caller frees.
mano_text_result_t mano_library_fallback_message(mano_operation_kind_t type);

#endif // MANO_GAME_RECORDING_LIBRARY_WORKER_H
