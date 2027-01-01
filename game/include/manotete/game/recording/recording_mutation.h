#ifndef MANO_GAME_RECORDING_RECORDING_MUTATION_H
#define MANO_GAME_RECORDING_RECORDING_MUTATION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/recording/library_worker.h"

/// Runs the filesystem side of one library mutation — rename, import or remove
/// — against the recording library root, recording any failure on the job.
/// @return Always false, so callers can return it directly.
bool mano_recording_mutation_fail_job(mano_mutation_job_t *job,
                                      const char *detail, size_t detail_size,
                                      const char *fallback_key,
                                      size_t fallback_key_size);

/// Fills `job.error` with the localized text of `text_key`; returns false.
bool mano_recording_mutation_fail_key(const mano_mutation_job_t *job,
                                      const char *text_key,
                                      size_t text_key_size);

/// Trashes or removes `job.directory`; true when it landed.
bool mano_recording_mutation_discard(const char *root, size_t root_size,
                                     const char *directory,
                                     size_t directory_size);

/// Renames the job's recording folder and updates its manifest name, staging a
/// case-only rename through a temporary sibling first.
bool mano_recording_mutation_rename(const char *root, size_t root_size,
                                    const mano_mutation_job_t *job);

/// Imports the job's package archive into the library root and prunes the
/// library back to its limits.
bool mano_recording_mutation_import(const char *root, size_t root_size,
                                    const mano_mutation_job_t *job);

#endif // MANO_GAME_RECORDING_RECORDING_MUTATION_H
