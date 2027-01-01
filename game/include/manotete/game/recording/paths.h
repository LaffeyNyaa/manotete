#ifndef MANO_GAME_RECORDING_PATHS_H
#define MANO_GAME_RECORDING_PATHS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/paths_types.h"

/// The directory under the user data directory that holds every recording.
#define MANO_RECORDINGS_DIRECTORY_NAME "recordings"

/// The suffix an exported recording package carries.
#define MANO_PACKAGE_EXTENSION ".manoteterecord"

/// Version of the on-disk recording layout; version 3 adds script playback
/// events and version 4 adds item action outcomes with their copied images.
#define MANO_RECORDING_FORMAT_VERSION 4

/// Older layouts stay readable, so scans, imports and loads must not treat a
/// version-1 manifest as incompatible.
#define MANO_RECORDING_LEGACY_FORMAT_VERSION 1

/// How many recordings are kept; the oldest are pruned first.
#define MANO_RECORDING_MAX_RECORDINGS 20U

/// Total bytes every recording of the library may use together.
#define MANO_RECORDING_MAX_TOTAL_BYTES (2ULL * 1024ULL * 1024ULL * 1024ULL)

/// How often buffered events and queued media reach the disk while a game runs.
#define MANO_RECORDING_FLUSH_INTERVAL_MS 2000ULL

/// File names inside one recording directory.
#define MANO_RECORDING_MANIFEST_NAME "manifest.json"
#define MANO_RECORDING_MAP_NAME "map.json"
#define MANO_RECORDING_CHARACTERS_NAME "characters.jsonl"
#define MANO_RECORDING_EVENTS_NAME "events.jsonl"
#define MANO_RECORDING_ASSETS_NAME "assets"
#define MANO_RECORDING_VOICES_NAME "voices"
#define MANO_RECORDING_DONE_NAME "done"

/// Every private entry of the recordings root hides behind a leading dot.
#define MANO_RECORDING_TRASH_DIRECTORY_NAME ".trash"
#define MANO_RECORDING_LOCK_FILE_PREFIX ".lock-"

/// How often a holder rewrites its lock and how long an untouched lock stays
/// believable, with the clock skew tolerated in the other direction.
#define MANO_RECORDING_LOCK_BEAT_MS 5000ULL
#define MANO_RECORDING_LOCK_STALE_MS 30000LL
#define MANO_RECORDING_LOCK_SKEW_MS 60000LL

/// How many numbered names a single claim tries before it gives up.
#define MANO_RECORDING_MAX_NAME_CLAIMS 64ULL

/// True when `version` is one this build reads.
bool mano_format_version_supported(int version);

/// True when `name` starts with a dot, so listing skips trash and lock files.
bool mano_hidden_entry(const char *name, size_t name_size);

/// Wall-clock milliseconds since the Unix epoch.
int64_t mano_wall_clock_ms(void);

/// The recordings root below the user data directory.
/// @return OK and the owned path, which the caller frees.
mano_text_result_t mano_recordings_root(const char *user_dir,
                                        size_t user_dir_size);

/// Builds the on-disk name of a recording: room, map and millisecond wall
/// clock, with illegal file-name characters replaced.
/// @return OK and the owned name, which the caller frees.
mano_text_result_t mano_recording_name(mano_recording_labels_t labels,
                                       int64_t unix_ms);

/// The `index`th candidate name for `base`; index one is the untouched base.
/// @return OK and the owned name, which the caller frees.
mano_text_result_t mano_numbered_recording_name(const char *base,
                                                size_t base_size,
                                                uint64_t index);

/// Creates a directory for a new recording under `root`, retrying numbered
/// candidates. Creation is the atomic claim, so two instances cannot collide.
/// @return OK and the owned name, empty on failure; the caller frees `text`.
mano_text_result_t mano_claim_recording_directory(const char *root,
                                                  size_t root_size,
                                                  const char *base,
                                                  size_t base_size);

/// @return OK and the owned trash directory path, which the caller frees.
mano_text_result_t mano_trash_directory(const char *root, size_t root_size);

/// The last component of a path, for the name a recording carries into trash.
/// @return OK and the owned name, which the caller frees.
mano_text_result_t mano_entry_name(const char *path, size_t path_size);

/// A recording's own name plus the token that makes its trash entry unique.
/// @return OK and the owned entry name, which the caller frees.
mano_text_result_t mano_trash_entry_name(mano_trash_label_t label);

/// Moves the request's recording into its root's trash; false when it stayed
/// put, which the caller logs and skips rather than reports.
bool mano_trash_recording(mano_trash_request_t request);

/// Empties the root's trash. An entry another process still holds is left for
/// a later sweep.
void mano_sweep_trash(const char *root, size_t root_size);

/// The token this process stamps into its lock file names.
const char *mano_activity_owner_token(const size_t *token_size);

/// Opens a holder's claim on `directory` without writing anything; the caller
/// queues `mano_write_activity_lock` and later calls `mano_activity_beat_due`.
/// @return The claim whose `lock_path` the caller frees.
mano_activity_claim_t mano_take_activity_claim(const char *directory,
                                               size_t directory_size,
                                               uint64_t now_ticks);

/// Releases the claim's lock path; NULL is a no-op.
void mano_activity_claim_destroy(mano_activity_claim_t *claim);

/// Advances the holder's schedule and reports whether a rewrite is due now.
bool mano_activity_beat_due(mano_activity_claim_t *claim, uint64_t now_ticks);

/// Writes the lock file, whose only purpose is its modification time.
void mano_write_activity_lock(const mano_activity_claim_t *claim);

/// Removes this holder's own lock file.
void mano_drop_activity_lock(const mano_activity_claim_t *claim);

/// Whether a write stamped `written_ms` is still live work seen at `clock`.
bool mano_activity_recent(mano_activity_clock_t clock, int64_t written_ms);

/// Whether a holder beat its lock in `directory` recently enough to still be
/// inside; stale locks are removed on sight.
bool mano_recording_locked(const char *directory, size_t directory_size);

/// Whether the journal of an unfinished recording was appended to inside the
/// stale window.
bool mano_recording_being_written(const char *directory, size_t directory_size);

#endif // MANO_GAME_RECORDING_PATHS_H
