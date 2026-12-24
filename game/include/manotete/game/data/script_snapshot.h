#ifndef MANOTETE_GAME_DATA_SCRIPT_SNAPSHOT_H
#define MANOTETE_GAME_DATA_SCRIPT_SNAPSHOT_H

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"

namespace manotete::game::data {
class store;

/// The sidecar layout a script keeps its snapshot under, relative to the user
/// directory: `scripts/<id>/snapshot/characters/<id>/character.json` plus the
/// captured files, and `scripts/<id>/snapshot/map/` with the captured map.
inline constexpr std::string_view script_snapshot_folder = "snapshot";

/// The sidecar snapshot a script keeps of its cast and bound map.
class script_snapshot_io {
  public:
    /// Reads the snapshot sidecars of one script into its document; a missing
    /// or damaged sidecar reads as absent, because an old script has none and a
    /// damaged one still leaves the library fallback usable.
    static void script_snapshot_load(const store &data,
                                     script_document &script);

    /// Merges the local state of every referenced character and the bound map
    /// into the script's snapshot, keeping entries the library lost, and
    /// materializes the changed sidecars with their files; true when the
    /// snapshot changed. The merge never removes: a locally deleted character,
    /// expression or music survives inside the snapshot so old references keep
    /// working.
    static bool script_snapshot_sync(store &data, script_document &script);

    /// Writes the snapshot documents of one script without touching its asset
    /// files, for the load-time path repair and the package import, where the
    /// files already sit at their rewritten paths.
    static bool script_snapshot_write(const store &data,
                                      const script_document &script);

    /// Repoints one character entry inside the snapshot after its library
    /// folder moved; the caller renames the sidecar folder first and skips the
    /// rewrite when that fails, so the entry keeps pointing at files that
    /// exist.
    static void script_snapshot_rename_character(script_document &script,
                                                 const id_pair &rename);

    /// Repoints the snapshot's bound map after its library folder moved; the
    /// sidecar folder is named for the script, so no file moves.
    static void script_snapshot_rename_map(script_document &script,
                                           const id_pair &rename);

    static bool script_snapshot_has_character(const script_document &script,
                                              std::string_view id);

    /// Moves one captured character's sidecar folder to its renamed id, under
    /// the script folder named by `script_id`; false when the folder exists but
    /// refuses to move, which leaves the entry and its files together.
    static bool script_snapshot_rename_character_folder(
        const store &data, std::string_view script_id, const id_pair &rename);

    /// Parses a packaged snapshot character document and repaths its files from
    /// the pair's old script prefix to the new one, rewriting the root in
    /// place; false when the root does not parse, which leaves it untouched.
    static bool
    script_snapshot_rewrite_character_json(nlohmann::ordered_json &root,
                                           std::string_view id,
                                           const path_prefix_pair &prefixes);

    /// The map form of the character repath for packaged
    /// `snapshot/map/map.json`.
    static bool
    script_snapshot_rewrite_map_json(nlohmann::ordered_json &root,
                                     const path_prefix_pair &prefixes);
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_SCRIPT_SNAPSHOT_H
