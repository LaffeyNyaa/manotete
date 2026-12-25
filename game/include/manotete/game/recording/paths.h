#ifndef MANOTETE_GAME_RECORDING_PATHS_H
#define MANOTETE_GAME_RECORDING_PATHS_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::game::recording {
/// The directory under the user data directory that holds every recording.
inline constexpr std::string_view recordings_directory_name = "recordings";

/// The suffix an exported recording package carries.
inline constexpr std::string_view package_extension = ".manoteterecord";

/// Version of the on-disk recording layout; version 3 journals add script
/// playback events and version 4 adds item action outcomes with their copied
/// images, and older layouts stay readable because their journals simply carry
/// no events they never recorded.
inline constexpr int format_version = 4;

/// Older layouts stay readable, so scans, imports and loads must not treat a
/// version-1 manifest as incompatible or rewrite it as a newer one.
inline constexpr int legacy_format_version = 1;

bool format_version_supported(int version);

/// How many recordings are kept; the oldest are pruned first.
inline constexpr std::size_t max_recordings = 20;

/// Total bytes every recording of the library may use together.
inline constexpr std::uint64_t max_total_bytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;

/// How often buffered events and queued media reach the disk while a game
/// runs, so a crash loses at most this much.
inline constexpr std::uint64_t flush_interval_ms = 2000;

/// File names inside one recording directory.
inline constexpr std::string_view manifest_name = "manifest.json";

inline constexpr std::string_view map_name = "map.json";

inline constexpr std::string_view characters_name = "characters.jsonl";

inline constexpr std::string_view events_name = "events.jsonl";

inline constexpr std::string_view assets_name = "assets";

inline constexpr std::string_view voices_name = "voices";

/// The marker written last; its presence means the recording was finalized.
inline constexpr std::string_view done_name = "done";

/// Every private entry of the recordings root hides behind a leading dot:
/// staging siblings, a holder's activity lock and the trash. The rule is
/// applied explicitly by listing and naming code, because a library must not
/// inherit whatever a platform glob happens to decide about dot files.
bool hidden_entry(std::string_view name);

/// Where a recording waits once its deletion was blocked: an entry another
/// window still has open is renamed out of the library instead of deleted,
/// because deleting the files under that window is what used to raise a
/// file-error dialog on every sweep.
inline constexpr std::string_view trash_directory_name = ".trash";

/// The prefix of the lock file one holder writes inside a recording directory.
/// Every holder gets a file of its own instead of a shared one, so releasing
/// never has to know who else is still inside.
inline constexpr std::string_view lock_file_prefix = ".lock-";

/// How often a holder rewrites its lock while it keeps a recording, and how
/// long a lock nobody rewrote stays believable. The second value is well above
/// the first so a paused frame or a busy disk does not make a live recording
/// look dead.
inline constexpr std::uint64_t lock_beat_ms = 5000;

inline constexpr std::int64_t lock_stale_ms = 30000;

/// A stamp that runs ahead of the reader's clock within this span still marks
/// live work: clocks jump and two machines never agree exactly. Beyond it the
/// lock belongs to a process that died, which is what lets a crashed window's
/// recording be recovered instead of staying locked forever.
inline constexpr std::int64_t lock_skew_ms = 60000;

/// How many numbered names a single claim tries before it gives up.
inline constexpr std::uint64_t max_name_claims = 64;

/// Wall-clock milliseconds since the epoch, the stamp recordings are named by
/// and activity locks are compared against.
std::int64_t wall_clock_ms();

/// The recordings root below the user data directory.
std::string recordings_root(const std::string &user_dir);

/// The room and map labels a recording's on-disk name is built from; bundled
/// so a swapped pair cannot compile.
struct recording_labels {
    std::string_view room;
    std::string_view map;
};

/// Builds the on-disk name of a recording: room, map and millisecond wall
/// clock. Illegal file-name characters are replaced.
std::string recording_name(const recording_labels &labels,
                           std::int64_t unix_ms);

/// The `index`th candidate name for `base`; index one is the untouched base, so
/// a first recording keeps the readable name the session deserves.
/// @throws std::bad_alloc when building the candidate name allocates.
std::string numbered_recording_name(std::string_view base, std::uint64_t index);

/// Creates a directory for a new recording under `root` and returns its name,
/// trying the next counter whenever a name is already taken. Creation is the
/// atomic step, so two windows that start in the same millisecond cannot end up
/// writing one recording into one directory the way listing-then-creating did.
/// Empty when nothing could be claimed.
std::string claim_recording_directory(const std::string &root,
                                      std::string_view base);

std::string trash_directory(std::string_view root);

/// The last component of a path, for the name a recording carries into the
/// trash or into a log line.
std::string entry_name(std::string_view path);

/// A recording's own name plus the token that makes its trash entry unique, so
/// a second deletion of the same recording cannot collide with the copy a
/// window still has open; bundled so a swapped pair cannot compile.
struct trash_label {
    std::string_view name;
    std::string_view token;
};

std::string trash_entry_name(const trash_label &label);

/// The recordings root whose trash receives the entry, and the recording
/// directory being moved; bundled so a swapped pair cannot compile.
struct trash_request {
    std::string_view root;
    std::string_view directory;
};

/// Moves the request's recording into its root's trash; false when it stayed
/// put, which the caller logs and skips rather than reports.
/// @throws std::bad_alloc or std::runtime_error on allocation or filesystem
/// access.
bool trash_recording(const trash_request &request);

/// Empties the root's trash. An entry another process still holds is left for a
/// later sweep, which is exactly why deletion goes this way at all.
void sweep_trash(const std::string &root);

/// One holder's claim on a recording directory, held by that holder alone: the
/// recorder and the playback each keep their own, and every file write it does
/// happens on a worker thread the owner already runs.
struct activity_claim {
    /// The full path of this holder's own lock file.
    std::string lock_path;

    /// Ticks at which the next rewrite is due.
    std::uint64_t next_beat = 0;
};

/// The token this process stamps into its lock file names: one per running
/// window, so a directory holds at most one lock per instance and a replay that
/// starts again simply rewrites the file it already left behind.
std::string_view activity_owner_token();

/// Opens a holder's claim on `directory`. Nothing is written here: the caller
/// queues the first `write_activity_lock` and every later one once
/// `activity_beat_due` asks for it.
activity_claim take_activity_claim(const std::string &directory,
                                   std::uint64_t now_ticks);

/// Wall-clock activity beat used by recording locks.
class activity_ops {
  public:
    /// Advances the holder's schedule and reports whether a rewrite is due now,
    /// so one frame can never queue the same write twice.
    static bool activity_beat_due(activity_claim &claim,
                                  std::uint64_t now_ticks);
};

/// Writes the lock file, whose only purpose is the timestamp it carries: the
/// freshness rule never reads its contents, so a write interrupted halfway
/// still keeps the recording out of another window's sweep. Worker only.
void write_activity_lock(const activity_claim &claim) noexcept;

/// Removes this holder's own lock. Worker thread only.
void drop_activity_lock(const activity_claim &claim) noexcept;

/// The clock a lock or journal stamp is judged against, bundled because every
/// member is the same type and a swapped pair would compile happily.
struct activity_clock {
    std::int64_t now_ms = 0;
    std::int64_t stale_ms = lock_stale_ms;
    std::int64_t skew_ms = lock_skew_ms;
};

/// Whether a write stamped `written_ms` is still live work seen at
/// `clock.now_ms`.
bool activity_recent(const activity_clock &clock, std::int64_t written_ms);

/// Whether a holder beat its lock in `directory` recently enough to still be
/// inside: the library neither finalizes nor moves such a recording, on this
/// machine or on any other window sharing the folder. Only the lock counts
/// here, because a journal stamp alone cannot tell a live recorder from one
/// that crashed seconds ago, and recovery must not wait on that.
bool recording_locked(const std::string &directory);

/// Whether the journal of an unfinished recording was appended to inside the
/// stale window: either its holder claimed the directory so recently that its
/// first lock beat is still in flight, or the recorder died before writing any.
/// Deleting waits for the second case, recovery does not.
bool recording_being_written(const std::string &directory);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PATHS_H
