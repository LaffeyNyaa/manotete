#ifndef MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_H
#define MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"

namespace manotete::game::data {
class store;
}

/// A self-contained room script archive: the script, its bound map, every
/// speaker and actor, and all of the files the host's server requires to stage
/// and publish the script for every player.
namespace manotete::game::script {
/// The fixed archive name of the room snapshot's root manifest.
inline constexpr std::string_view room_snapshot_manifest = "snapshot.json";

/// The file-count and uncompressed-size bounds the room server enforces on one
/// snapshot, mirrored here so an archive is never built only to be refused.
inline constexpr std::size_t room_snapshot_max_entries = 4096U;

inline constexpr std::uint64_t room_snapshot_max_bytes =
    256ULL * 1024ULL * 1024ULL;

/// One file a snapshot has to carry: a store-relative path and whether the
/// host's publishing rules require it. An optional file the library lacks is
/// simply left out.
struct room_snapshot_file {
    std::string rel;
    bool required = false;
};

/// Why a snapshot could not be built; the caller maps each value to one
/// localized, non-fatal feedback line.
enum class room_snapshot_status : std::uint8_t {
    Ok = 0,
    ScriptMissing,
    FileMissing,
    FileTooLarge,
    TooManyFiles,
    TotalTooLarge,
    WriteFailed,
    Failed,
};

/// The outcome of one snapshot build; `detail` names the file or script behind
/// a failure for the log line.
struct room_snapshot_result {
    room_snapshot_status status = room_snapshot_status::Ok;
    std::string detail;
};

/// A copy of the parts of the library a snapshot reads, taken on the main
/// thread so the background builder never touches the live store.
struct room_snapshot_source {
    std::string user_dir;
    std::vector<data::character> characters;
    std::vector<data::map> maps;
    std::vector<data::script_document> scripts;
};

/// Copies the library state a snapshot needs; the caller takes it on the main
/// thread and hands the copy to the builder worker.
room_snapshot_source capture_room_snapshot_source(const data::store &data);

/// Selects the asset files the snapshot needs, mirroring the host's publishing
/// set: every bound-map scene image and music track, each voice-ready line's
/// voice and each matched actor sprite are required, while the map thumbnail
/// and a referenced character's other assets are carried when the library has
/// them. Character and map documents are not listed here because the builder
/// writes them from the loaded models.
std::vector<room_snapshot_file>
room_snapshot_files(const data::script_document &script,
                    const data::map *bound_map,
                    std::span<const data::character> characters);

/// Packs the named library script and everything it references into one ZIP at
/// `output_path`; a failed write can leave a partial file there, so the caller
/// removes it. The output's parent directory must already exist.
/// @throws std::bad_alloc or std::runtime_error on allocation or snapshot I/O.
room_snapshot_result build_room_snapshot(const room_snapshot_source &source,
                                         std::string_view script_name,
                                         const std::string &output_path);
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_ROOM_SNAPSHOT_H
