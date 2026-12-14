#ifndef MANOTETE_GAME_RECORDING_PATHS_H
#define MANOTETE_GAME_RECORDING_PATHS_H

#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::game::recording {
/** The directory under the user data directory that holds every recording. */
inline constexpr std::string_view recordings_directory_name = "recordings";

/** The suffix an exported recording package carries. */
inline constexpr std::string_view package_extension = ".manoteterecord";

/** Version of the on-disk recording layout; version 1 stays readable because
    its journals simply carry no music events. */
inline constexpr int format_version = 2;

/** Older layouts stay readable, so scans, imports and loads must not treat a
    version-1 manifest as incompatible or rewrite it as a newer one. */
inline constexpr int legacy_format_version = 1;

bool format_version_supported(int version);

/** How many recordings are kept; the oldest are pruned first. */
inline constexpr std::size_t max_recordings = 20;

/** Total bytes every recording of the library may use together. */
inline constexpr std::uint64_t max_total_bytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;

/** How often buffered events and queued media reach the disk while a game
    runs, so a crash loses at most this much. */
inline constexpr std::uint64_t flush_interval_ms = 2000;

/** File names inside one recording directory. */
inline constexpr std::string_view manifest_name = "manifest.json";

inline constexpr std::string_view map_name = "map.json";

inline constexpr std::string_view characters_name = "characters.jsonl";

inline constexpr std::string_view events_name = "events.jsonl";

inline constexpr std::string_view assets_name = "assets";

inline constexpr std::string_view voices_name = "voices";

/** The marker written last; its presence means the recording was finalized. */
inline constexpr std::string_view done_name = "done";

/** The recordings root below the user data directory. */
std::string recordings_root(const std::string &user_dir);

/** The room and map labels a recording's on-disk name is built from; bundled
    so a swapped pair cannot compile. */
struct recording_labels {
    std::string_view room;
    std::string_view map;
};

/** Builds the on-disk name of a recording: room, map and millisecond wall
    clock. Illegal file-name characters are replaced. */
std::string recording_name(const recording_labels &labels,
                           std::int64_t unix_ms);

/** Makes `name` unique among the directories under `root`, appending a
    counter when needed. */
std::string unique_recording_name(const std::string &root,
                                  std::string_view name);
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PATHS_H
