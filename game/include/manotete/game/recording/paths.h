#pragma once

#include <cstdint>
#include <string>

namespace manotete::game::recording {

/** The directory under the user data directory that holds every recording. */
inline constexpr const char *recordings_directory_name = "recordings";

/** The archive extension of one exported recording package. */
inline constexpr const char *package_extension = ".manoteterecord";

/** Version of the on-disk recording layout; version 1 stays readable because
    its journals simply carry no music events. */
inline constexpr int format_version = 2;

/** Older layouts stay readable, so scans, imports and loads must not treat a
    version-1 manifest as incompatible or rewrite it as a newer one. */
inline constexpr int legacy_format_version = 1;

inline bool format_version_supported(int version) {
    return version == legacy_format_version || version == format_version;
}

/** How many recordings are kept; the oldest are pruned first. */
inline constexpr std::size_t max_recordings = 20;

/** Total bytes every recording of the library may use together. */
inline constexpr std::uint64_t max_total_bytes =
    2ULL * 1024ULL * 1024ULL * 1024ULL;

/** How often buffered events and queued media reach the disk while a game
    runs, so a crash loses at most this much. */
inline constexpr std::uint64_t flush_interval_ms = 2000;

/** File names inside one recording directory. */
inline constexpr const char *manifest_name = "manifest.json";

inline constexpr const char *map_name = "map.json";

inline constexpr const char *characters_name = "characters.jsonl";

inline constexpr const char *events_name = "events.jsonl";

inline constexpr const char *assets_name = "assets";

inline constexpr const char *voices_name = "voices";

/** The marker written last; its presence means the recording was finalized. */
inline constexpr const char *done_name = "done";

/** The recordings root below the user data directory. */
std::string recordings_root(const std::string &user_dir);

/** Builds the on-disk name of a recording: room, map and millisecond wall
    clock. Illegal file-name characters are replaced. */
std::string recording_name(const std::string &room_name,
                           const std::string &map_name, std::int64_t unix_ms);

/** Makes `name` unique among the directories under `root`, appending a
    counter when needed. */
std::string unique_recording_name(const std::string &root,
                                  const std::string &name);

} // namespace manotete::game::recording
