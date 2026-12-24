#ifndef MANOTETE_GAME_RECORDING_MANIFEST_H
#define MANOTETE_GAME_RECORDING_MANIFEST_H

#include <cstdint>
#include <optional>
#include <string>

namespace manotete::game::recording {
struct manifest {
    int format_version = 0;
    int protocol_version = 0;
    std::string name;
    std::string room_name;
    std::string map_id;
    std::string map_name;

    /// Wall-clock start and end in milliseconds since the epoch.
    std::int64_t start_ms = 0;

    std::int64_t end_ms = 0;

    /// Playable length in milliseconds, from the recorded event stream.
    std::uint64_t duration_ms = 0;

    /// Asset path of the map thumbnail, relative to the assets directory.
    std::string thumbnail;

    /// Whether the room synthesized voices; only then the voice hint shows.
    bool voice_synthesis = false;

    /// Set on a recording finalized from a crashed or interrupted session.
    bool recovered = false;
};

/// Recording manifest format version and disk I/O helpers.
class manifest_io {
  public:
    /// Reads the manifest of `directory`; false and a localized error when it
    /// is missing or unreadable.
    static bool read_manifest(const std::string &directory, manifest &out,
                              std::string &error);

    /// The format version recorded in `directory`'s manifest, or nullopt when
    /// the manifest cannot be read or names no integer version.
    static std::optional<int>
    manifest_format_version(const std::string &directory);

    /// Writes the manifest of `directory`, replacing the previous copy in one
    /// rename so an interrupted save cannot leave it truncated.
    static bool write_manifest(const std::string &directory,
                               const manifest &value, std::string &error);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_MANIFEST_H
