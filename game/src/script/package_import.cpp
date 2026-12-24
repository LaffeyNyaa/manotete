#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {
using package_payload = std::pair<std::string, std::vector<std::uint8_t>>;

struct package_import_io {

    static void rollback_writes(std::vector<pending_write> &writes) {
        for (auto &item : writes | std::views::reverse) {
            if (item.had_original) {
                try {
                    engine::platform::file::file_io::write_atomic(
                        item.path, item.original.data(), item.original.size());
                } catch (const std::exception &error) {
                    // The engine already reported this restore, and the
                    // remaining files still need theirs, so the rollback keeps
                    // going.
                    engine::core::log_warning(
                        engine::i18n::key::logFileWriteFailed,
                        item.path.c_str(), error.what());
                }
            } else {
                engine::platform::file::file_io::remove(item.path);
            }
        }
    }

    /// The sub-objects a script package manifest is built from. They travel as
    /// one value because three output `json &` in a row assign a map document
    /// into the script slot without any type error; a v2 manifest fills only
    /// the script.
    struct manifest_parts {
        int version = 0;
        json script;
        json map;
        json assets;
    };

    /// Reads the archive and validates the manifest shape every import relies
    /// on, handing the sub-objects out so the caller never re-checks a field.
    /// @param data Store holding the in-memory library and its documents.
    /// @param package_path Read-only std::string borrowed for the call.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param parts Borrowed manifest_parts supplied by the caller.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    static bool read_package_manifest(
        const data::store &data, const std::string &package_path,
        std::vector<engine::platform::archive::entry> &entries,
        manifest_parts &parts) {
        std::string local = package_path;
        std::string temporary;

        if (engine::platform::file::file_io::is_content_uri(package_path)) {
            temporary = engine::platform::file::join({
                .directory = data.user_dir(),
                .name = ".manotete_uri_read_" +
                        engine::platform::file::file_io::random_token(16),
            });

            if (!engine::platform::file::file_io::copy_stream(
                    {.source = package_path, .destination = temporary})) {
                engine::platform::file::file_io::remove(temporary);
                return false;
            }

            local = temporary;
        }

        const bool opened =
            engine::platform::archive::archive_io::read(local, entries);

        if (!temporary.empty()) {
            engine::platform::file::file_io::remove(temporary);
        }

        if (!opened) {
            return false;
        }

        const auto manifest_entry = std::ranges::find_if(
            entries, [](const engine::platform::archive::entry &entry) {
                return entry.name == manifest_name;
            });

        if (manifest_entry == entries.end()) {
            return false;
        }

        json manifest;

        try {
            manifest = json::parse(manifest_entry->bytes.begin(),
                                   manifest_entry->bytes.end());
        } catch (const std::exception &) {
            return false;
        }

        if (!manifest.is_object()) {
            return false;
        }

        const auto version = manifest.find("version");
        const auto script_json = manifest.find("script");

        if (version == manifest.end() || !version->is_number() ||
            script_json == manifest.end() || !script_json->is_object()) {
            return false;
        }

        parts.version = version->get<int>();

        if (parts.version != package_version &&
            parts.version != package_version_v1) {
            return false;
        }

        if (parts.version == package_version_v1) {
            // A v1 manifest carries the bound map and the flat asset list; a v2
            // one names neither, because the whole tree travels under `data/`.
            const auto map_json = manifest.find("map");
            const auto assets_json = manifest.find("assets");

            if (map_json == manifest.end() || !map_json->is_object() ||
                assets_json == manifest.end() || !assets_json->is_array()) {
                return false;
            }

            parts.map = *map_json;
            parts.assets = *assets_json;
        }

        parts.script = *script_json;

        return true;
    }

    /// Validates the imported name the way every user-facing import does, so a
    /// blank, unusable or already taken name never reaches the filesystem.
    /// @param data Store holding the in-memory library and its documents.
    /// @param destination Target path or owner receiving the copied data.
    /// @return The requested value, or nullopt when none is available.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    static std::optional<package_result>
    validate_import_name(const data::store &data,
                         const std::string &destination) {
        if (destination.empty()) {
            return fail(engine::i18n::key::errNameEmpty);
        }

        if (!data::name_usable(destination)) {
            return fail_named(engine::i18n::key::packageErrorName, destination);
        }

        const bool taken = !data::script_name_available(data, destination) ||
                           engine::platform::file::file_io::exists(
                               engine::platform::file::join({
                                   .directory = data.user_dir(),
                                   .name = "scripts/" + destination,
                               }));

        if (taken) {
            return fail(engine::i18n::key::scriptErrorNameTaken);
        }

        return std::nullopt;
    }

    /// The map id the script was packaged with, and the map name the package
    /// wants the import to move it to; both stay empty when the manifest omits
    /// them.
    struct imported_map_ids {
        std::string old_id;
        std::string new_id;
    };

    static imported_map_ids read_map_ids(const json &map_root) {
        imported_map_ids ids;

        if (const auto field = map_root.find("id");
            field != map_root.end() && field->is_string()) {
            ids.old_id = field->get<std::string>();
        }

        if (const auto field = map_root.find("name");
            field != map_root.end() && field->is_string()) {
            ids.new_id = data::name_trim(field->get<std::string>());
        }

        return ids;
    }

    /// Collects every asset the v1 manifest names, keeping each relative path
    /// unique and refusing one that leaves the package's own tree.
    /// @param assets_root Read-only json borrowed for the call.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool collect_import_assets(
        const json &assets_root,
        std::vector<engine::platform::archive::entry> &entries,
        std::vector<package_payload> &payloads) {
        std::vector<std::string> asset_paths;

        for (const json &item : assets_root) {
            if (!item.is_string()) {
                return false;
            }

            const std::string relative = item.get<std::string>();

            if (!engine::platform::archive::archive_io::safe_relative(
                    relative)) {
                return false;
            }

            if (std::ranges::find(asset_paths, relative) != asset_paths.end()) {
                continue;
            }

            const std::string entry_name = std::string(asset_prefix) + relative;

            const auto asset = std::ranges::find_if(
                entries,
                [&entry_name](const engine::platform::archive::entry &e) {
                    return e.name == entry_name;
                });

            if (asset == entries.end()) {
                return false;
            }

            asset_paths.push_back(relative);

            payloads.emplace_back(relative, std::move(asset->bytes));
        }

        return true;
    }

    /// Collects every `data/` entry of a v2 package as one payload; a relative
    /// path that leaves the tree fails the import instead of writing anywhere.
    /// @param entries Caller-owned list of entries to inspect or extend.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool collect_tree_payloads(
        const std::vector<engine::platform::archive::entry> &entries,
        std::vector<package_payload> &payloads) {
        std::vector<std::string> seen;

        for (const engine::platform::archive::entry &item : entries) {
            const std::string_view prefix = data_prefix;

            if (!item.name.starts_with(prefix)) {
                continue;
            }

            const std::string relative = item.name.substr(prefix.size());

            if (!engine::platform::archive::archive_io::safe_relative(
                    relative)) {
                return false;
            }

            if (std::ranges::find(seen, relative) != seen.end()) {
                continue;
            }

            seen.push_back(relative);
            payloads.emplace_back(relative, item.bytes);
        }

        return true;
    }

    /// Moves the imported document and its assets from the id they were
    /// packaged under to the name this library stores them as.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param old_id Identifier before the rename.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_map_id Read-only std::string borrowed for the call.
    /// @param new_map_id Read-only std::string borrowed for the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void rewrite_imported_paths(data::script_document &imported,
                                       std::vector<package_payload> &payloads,
                                       const std::string &old_id,
                                       const std::string &destination,
                                       const std::string &old_map_id,
                                       const std::string &new_map_id) {
        const std::string script_from = "scripts/" + old_id + "/";
        const std::string script_to = "scripts/" + destination + "/";

        const data::path_prefix_pair script_prefixes{
            .from = script_from,
            .to = script_to,
        };

        for (data::script_scene_entry &scene : imported.scenes) {
            for (data::script_line &line : scene.lines) {
                line.voice =
                    data::rewrite_path_prefix(line.voice, script_prefixes);
            }
        }

        std::optional<data::path_prefix_pair> map_prefixes;

        if (!old_map_id.empty() && !new_map_id.empty()) {
            map_prefixes = data::path_prefix_pair{
                .from = "maps/" + old_map_id + "/",
                .to = "maps/" + new_map_id + "/",
            };
        }

        for (auto &payload : payloads) {
            payload.first =
                data::rewrite_path_prefix(payload.first, script_prefixes);

            if (map_prefixes.has_value()) {
                payload.first =
                    data::rewrite_path_prefix(payload.first, *map_prefixes);
            }
        }
    }

    /// Stores the imported document under the name this library keeps it as, so
    /// the document, its asset paths and its map reference all carry the new
    /// name.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_map_id Read-only std::string borrowed for the call.
    /// @param new_map_id Read-only std::string borrowed for the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void adopt_import_names(data::script_document &imported,
                                   std::vector<package_payload> &payloads,
                                   const std::string &destination,
                                   const std::string &old_map_id,
                                   const std::string &new_map_id) {
        const std::string old_id = imported.id;

        imported.id = destination;
        imported.name = destination;

        if (!old_map_id.empty() && !new_map_id.empty() &&
            imported.map_id == old_map_id) {
            imported.map_id = new_map_id;
        }

        package_import_io::rewrite_imported_paths(
            imported, payloads, old_id, destination, old_map_id, new_map_id);
    }

    /// Repoints the snapshot documents inside a v2 package's payloads, so the
    /// captured files keep pointing at the script folder they land in.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @param old_id Identifier before the rename.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    static void
    rewrite_snapshot_payloads(std::vector<package_payload> &payloads,
                              const std::string &destination,
                              const std::string &old_id) {
        const std::string script_from = "scripts/" + old_id + "/";
        const std::string script_to = "scripts/" + destination + "/";

        const data::path_prefix_pair prefixes{
            .from = script_from,
            .to = script_to,
        };

        const std::string characters =
            "scripts/" + destination + "/snapshot/characters/";

        for (package_payload &payload : payloads) {
            if (!payload.first.starts_with(characters) ||
                !payload.first.ends_with("/character.json")) {
                continue;
            }

            const std::size_t id_begin = characters.size();
            const std::size_t id_end = payload.first.rfind("/character.json");

            const std::string id =
                payload.first.substr(id_begin, id_end - id_begin);

            json root;

            try {
                root =
                    json::parse(payload.second.begin(), payload.second.end());
            } catch (const std::exception &) {
                continue;
            }

            if (!data::script_snapshot_io::
                    script_snapshot_rewrite_character_json(root, id,
                                                           prefixes)) {
                continue;
            }

            const std::string text = root.dump(4);
            payload.second.assign(text.begin(), text.end());
        }

        const std::string map_document =
            "scripts/" + destination + "/snapshot/map/map.json";

        for (package_payload &payload : payloads) {
            if (payload.first != map_document) {
                continue;
            }

            json root;

            try {
                root =
                    json::parse(payload.second.begin(), payload.second.end());
            } catch (const std::exception &) {
                continue;
            }

            if (!data::script_snapshot_io::script_snapshot_rewrite_map_json(
                    root, prefixes)) {
                continue;
            }

            const std::string text = root.dump(4);
            payload.second.assign(text.begin(), text.end());
        }
    }

    /// Stores the imported document and its assets into the staging directory;
    /// a failure leaves the caller to remove the whole directory.
    /// @param temporary_dir Read-only std::string borrowed for the call.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param imported Newly imported document before its ids are rewritten.
    /// @param destination Target path or owner receiving the copied data.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    static bool assemble_import(const std::string &temporary_dir,
                                const std::vector<package_payload> &payloads,
                                const data::script_document &imported,
                                const std::string &destination) {
        bool has_document = false;

        for (const package_payload &payload : payloads) {
            if (payload.first == "scripts/" + destination + "/script.json") {
                has_document = true;
            }

            if (!write_bytes(
                    engine::platform::file::join(
                        {.directory = temporary_dir, .name = payload.first}),
                    payload.second)) {
                return false;
            }
        }

        if (has_document) {
            return true;
        }

        const json stored = script_to_json(imported);
        const std::string stored_text = stored.dump(4);

        return write_bytes(
            engine::platform::file::join({
                .directory = temporary_dir,
                .name = "scripts/" + destination + "/script.json",
            }),
            std::vector<std::uint8_t>(stored_text.begin(), stored_text.end()));
    }

    /// Commits each staged file over its final path, keeping a rollback copy of
    /// every replaced file so a mid-way failure restores the previous library.
    /// @param data Store holding the in-memory library and its documents.
    /// @param temporary_dir Read-only std::string borrowed for the call.
    /// @param payloads Asset payloads whose paths are rewritten in step.
    /// @param destination Target path or owner receiving the copied data.
    /// @return True when the operation succeeded; false on refusal or failure.
    /// @throws std::bad_alloc or std::exception when allocating or when file,
    /// JSON or engine
    ///         operations fail.
    static bool commit_import(const data::store &data,
                              const std::string &temporary_dir,
                              const std::vector<package_payload> &payloads,
                              const std::string &destination) {
        std::vector<pending_write> writes;
        writes.reserve(payloads.size() + 1U);

        const std::string document_rel =
            "scripts/" + destination + "/script.json";

        bool committed = true;

        auto stage = [&data, &temporary_dir, &writes,
                      &committed](const std::string &relative) {
            if (!committed) {
                return;
            }

            const std::string final_path = data.path(relative);
            pending_write write;
            write.path = final_path;

            try {
                if (engine::platform::file::file_io::exists(final_path)) {
                    write.had_original = true;

                    write.original =
                        engine::platform::file::file_io::read(final_path);
                }
            } catch (const std::exception &) {
                committed = false;
                return;
            }

            std::vector<std::uint8_t> bytes;

            try {
                bytes = engine::platform::file::file_io::read(
                    engine::platform::file::join(
                        {.directory = temporary_dir, .name = relative}));
            } catch (const std::exception &) {
                committed = false;
                return;
            }

            // Recorded before the write so a partial file is rolled back too.
            writes.push_back(std::move(write));

            if (!write_bytes(final_path, bytes)) {
                committed = false;
            }
        };

        for (const package_payload &payload : payloads) {
            stage(payload.first);
        }

        if (std::ranges::find_if(
                payloads, [&document_rel](const package_payload &payload) {
                    return payload.first == document_rel;
                }) == payloads.end()) {
            stage(document_rel);
        }

        if (!committed) {
            package_import_io::rollback_writes(writes);
            return false;
        }

        return true;
    }
};
} // namespace

package_result script_package_io::stage_script_import(
    const data::store &data, const std::string &package_path,
    data::script_document &document, std::string &imported_id) {
    std::vector<engine::platform::archive::entry> entries;
    package_import_io::manifest_parts manifest;

    if (!package_import_io::read_package_manifest(data, package_path, entries,
                                                  manifest)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    data::script_document imported;

    if (!script_from_json(manifest.script, imported)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string destination = data::name_trim(imported.name);

    if (std::optional<package_result> invalid =
            package_import_io::validate_import_name(data, destination)) {
        return std::move(*invalid);
    }

    const package_import_io::imported_map_ids map_ids =
        package_import_io::read_map_ids(manifest.map);

    if (manifest.version == package_version_v1 && !map_ids.new_id.empty() &&
        !data::name_usable(map_ids.new_id)) {
        return fail_named(engine::i18n::key::packageErrorName, map_ids.new_id);
    }

    std::vector<package_payload> payloads;

    if (manifest.version == package_version) {
        if (!package_import_io::collect_tree_payloads(entries, payloads)) {
            return fail(engine::i18n::key::scriptErrorInvalidPackage);
        }
    } else if (!package_import_io::collect_import_assets(manifest.assets,
                                                         entries, payloads)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string old_id = imported.id;

    if (manifest.version == package_version_v1) {
        package_import_io::adopt_import_names(imported, payloads, destination,
                                              map_ids.old_id, map_ids.new_id);

        // A v1 package named library assets it no longer writes: they were
        // either dead weight or a silent overwrite of this machine's own
        // files, so everything outside the script folder is dropped.
        const std::string keep = "scripts/" + destination + "/";

        std::erase_if(payloads, [&keep](const package_payload &payload) {
            return !payload.first.starts_with(keep);
        });
    } else {
        package_import_io::adopt_import_names(imported, payloads, destination,
                                              {}, {});

        package_import_io::rewrite_snapshot_payloads(payloads, destination,
                                                     old_id);
    }

    const std::string temporary_dir = engine::platform::file::join({
        .directory = data.user_dir(),
        .name = ".manotetescript_import_" +
                engine::platform::file::file_io::random_token(16),
    });

    if (!engine::platform::file::file_io::make_dir(temporary_dir)) {
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!package_import_io::assemble_import(temporary_dir, payloads, imported,
                                            destination)) {
        engine::platform::file::file_io::remove_tree_quiet(temporary_dir);
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!package_import_io::commit_import(data, temporary_dir, payloads,
                                          destination)) {
        engine::platform::file::file_io::remove_tree_quiet(temporary_dir);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    engine::platform::file::file_io::remove_tree_quiet(temporary_dir);

    // The imported snapshot sidecars are already on disk at their rewritten
    // paths, so the document leaves the import with its own cast and map.
    data::script_snapshot_io::script_snapshot_load(data, imported);

    document = std::move(imported);
    imported_id = destination;

    package_result result;
    result.ok = true;
    return result;
}

package_result script_package_io::import_script(data::store &data,
                                                const std::string &package_path,
                                                std::string &imported_id) {
    data::script_document imported;

    const package_result result = script_package_io::stage_script_import(
        data, package_path, imported, imported_id);

    if (result.ok) {
        data.scripts().push_back(std::move(imported));
    }

    return result;
}
} // namespace manotete::game::script
