#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_IO_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_IO_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/archive.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
/// Reads a script package into the library: it validates the manifest, rewrites
/// the imported ids and every asset path to the name this library stores, and
/// stages the files so a failure midway restores what it replaced.
struct package_import_io {
    /// One staged file: the path it lands at inside the script folder and the
    /// bytes it carries.
    using package_payload = std::pair<std::string, std::vector<std::uint8_t>>;

    /// The sub-objects a script package manifest is built from. They travel as
    /// one value because three output `json &` in a row assign a map document
    /// into the script slot without any type error; a v2 manifest fills only
    /// the script.
    struct manifest_parts {
        int version = 0;
        nlohmann::ordered_json script;
        nlohmann::ordered_json map;
        nlohmann::ordered_json assets;
    };

    /// The map id the script was packaged with, and the map name the package
    /// wants the import to move it to; both stay empty when the manifest omits
    /// them.
    struct imported_map_ids {
        std::string old_id;
        std::string new_id;
    };

    /// Restores every file a half-finished commit replaced, in reverse order so
    /// a restore never lands a file this commit had already overwritten.
    /// @param writes Caller-owned rollback copies the commit recorded.
    /// @throws std::bad_alloc when the restore report formats or allocates.
    static void rollback_writes(std::vector<pending_write> &writes);

    /// Reads the archive and validates the manifest shape every import relies
    /// on, handing the sub-objects out so the caller never re-checks a field.
    /// @param data Store holding the in-memory library and its documents.
    /// @param package_path Read-only std::string borrowed for the call.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param parts Caller-owned manifest parts the read fills.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine operations fail.
    static bool read_package_manifest(
        const data::store &data, const std::string &package_path,
        std::vector<engine::platform::archive::entry> &entries,
        manifest_parts &parts);

    /// Validates the imported name the way every user-facing import does, so a
    /// blank, unusable or already taken name never reaches the filesystem.
    /// @param data Store holding the in-memory library and its documents.
    /// @param destination Target path or owner receiving the copied data.
    /// @return The requested value, or nullopt when none is available.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine operations fail.
    static std::optional<package_result>
    validate_import_name(const data::store &data,
                         const std::string &destination);

    /// Reads the map id and the target map name out of a v1 manifest, leaving
    /// either empty when the manifest omits it.
    /// @param map_root Read-only json borrowed for the call.
    /// @return The ids the manifest named, empty where it named none.
    /// @throws std::bad_alloc when a stored string is read.
    static imported_map_ids
    read_map_ids(const nlohmann::ordered_json &map_root);

    /// Collects every asset the v1 manifest names, keeping each relative path
    /// unique and refusing one that leaves the package's own tree.
    /// @param assets_root Read-only json borrowed for the call.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool collect_import_assets(
        const nlohmann::ordered_json &assets_root,
        std::vector<engine::platform::archive::entry> &entries,
        std::vector<package_payload> &payloads);

    /// Collects every `data/` entry of a v2 package as one payload; a relative
    /// path that leaves the tree fails the import instead of writing anywhere.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool collect_tree_payloads(
        const std::vector<engine::platform::archive::entry> &entries,
        std::vector<package_payload> &payloads);

    /// Moves the imported document and its assets from the id they were
    /// packaged under to the name this library stores them as, refusing a
    /// voice path that leaves the library.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param old_id Identifier before the rename.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_map_id Read-only std::string borrowed for the call.
    /// @param new_map_id Read-only std::string borrowed for the call.
    /// @return False when a rewritten voice path is not a safe relative path,
    /// or when a packaged id is not a single folder name.
    /// @throws std::bad_alloc when a rewritten path allocates.
    static bool rewrite_imported_paths(data::script_document &imported,
                                       std::vector<package_payload> &payloads,
                                       const std::string &old_id,
                                       const std::string &destination,
                                       const std::string &old_map_id,
                                       const std::string &new_map_id);

    /// Stores the imported document under the name this library keeps it as, so
    /// the document, its asset paths and its map reference all carry the new
    /// name.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_map_id Read-only std::string borrowed for the call.
    /// @param new_map_id Read-only std::string borrowed for the call.
    /// @return False when a rewritten asset path is not a safe relative path.
    /// @throws std::bad_alloc when a rewritten path allocates.
    static bool adopt_import_names(data::script_document &imported,
                                   std::vector<package_payload> &payloads,
                                   const std::string &destination,
                                   const std::string &old_map_id,
                                   const std::string &new_map_id);

    /// Repoints the snapshot documents inside a v2 package's payloads, so the
    /// captured files keep pointing at the script folder they land in.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_id Identifier before the rename.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine operations fail.
    static void
    rewrite_snapshot_payloads(std::vector<package_payload> &payloads,
                              const std::string &destination,
                              const std::string &old_id);

    /// Stores the imported document and its assets into the staging directory;
    /// a failure leaves the caller to remove the whole directory.
    /// @param temporary_dir Read-only std::string borrowed for the call.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param destination Target path or owner receiving the copied data.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine operations fail.
    static bool assemble_import(const std::string &temporary_dir,
                                const std::vector<package_payload> &payloads,
                                const data::script_document &imported,
                                const std::string &destination);

    /// Commits each staged file over its final path, keeping a rollback copy of
    /// every replaced file so a mid-way failure restores the previous library.
    /// @param data Store holding the in-memory library and its documents.
    /// @param temporary_dir Read-only std::string borrowed for the call.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine operations fail.
    static bool commit_import(const data::store &data,
                              const std::string &temporary_dir,
                              const std::vector<package_payload> &payloads,
                              const std::string &destination);
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_IMPORT_IO_H
