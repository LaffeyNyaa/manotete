#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {

using package_payload = std::pair<std::string, std::vector<std::uint8_t>>;

void rollback_writes(std::vector<pending_write> &writes) {
    for (auto it = writes.rbegin(); it != writes.rend(); ++it) {
        if (it->had_original) {
            try {
                engine::platform::file::write_atomic(
                    it->path, it->original.data(), it->original.size());
            } catch (const std::exception &) {
                // The engine already reported this restore, and the remaining
                // files still need theirs, so the rollback keeps going.
            }
        } else {
            engine::platform::file::remove(it->path);
        }
    }
}

/** Reads the archive and validates the manifest shape every import relies on,
    handing the three sub-objects out so the caller never re-checks a field. */
bool read_package_manifest(
    const std::string &package_path,
    std::vector<engine::platform::archive::entry> &entries, json &script_root,
    json &map_root, json &assets_root) {
    if (!engine::platform::archive::read(package_path, entries)) {
        return false;
    }

    const auto manifest_entry =
        std::find_if(entries.begin(), entries.end(),
                     [](const engine::platform::archive::entry &entry) {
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

    const auto version = manifest.find("version");
    const auto script_json = manifest.find("script");
    const auto map_json = manifest.find("map");
    const auto assets_json = manifest.find("assets");

    if (!manifest.is_object() || version == manifest.end() ||
        !version->is_number() || version->get<int>() != package_version ||
        script_json == manifest.end() || !script_json->is_object() ||
        map_json == manifest.end() || !map_json->is_object() ||
        assets_json == manifest.end() || !assets_json->is_array()) {
        return false;
    }

    script_root = *script_json;
    map_root = *map_json;
    assets_root = *assets_json;

    return true;
}

/** Validates the imported name the way every user-facing import does, so a
    blank, unusable or already taken name never reaches the filesystem. */
std::optional<package_result>
validate_import_name(const data::store &data, const std::string &destination) {
    if (destination.empty()) {
        return fail(engine::i18n::key::errNameEmpty);
    }

    if (!data::name_usable(destination)) {
        return fail_named(engine::i18n::key::packageErrorName, destination);
    }

    const bool taken =
        !data::script_name_available(data, destination) ||
        engine::platform::file::exists(engine::platform::file::join(
            data.user_dir(), "scripts/" + destination));

    if (taken) {
        return fail(engine::i18n::key::scriptErrorNameTaken);
    }

    return std::nullopt;
}

/** The map id the script was packaged with, and the map name the package wants
    the import to move it to; both stay empty when the manifest omits them. */
void read_map_ids(const json &map_root, std::string &old_map_id,
                  std::string &new_map_id) {
    if (const auto field = map_root.find("id");
        field != map_root.end() && field->is_string()) {
        old_map_id = field->get<std::string>();
    }

    if (const auto field = map_root.find("name");
        field != map_root.end() && field->is_string()) {
        new_map_id = data::name_trim(field->get<std::string>());
    }
}

/** Collects every asset the manifest names, keeping each relative path unique
    and refusing one that leaves the package's own tree. */
bool collect_import_assets(
    const json &assets_root,
    std::vector<engine::platform::archive::entry> &entries,
    std::vector<package_payload> &payloads) {
    std::vector<std::string> asset_paths;

    for (const json &item : assets_root) {
        if (!item.is_string()) {
            return false;
        }

        const std::string relative = item.get<std::string>();

        if (!engine::platform::archive::safe_relative(relative)) {
            return false;
        }

        if (std::find(asset_paths.begin(), asset_paths.end(), relative) !=
            asset_paths.end()) {
            continue;
        }

        const std::string entry_name = std::string(asset_prefix) + relative;

        const auto asset = std::find_if(
            entries.begin(), entries.end(),
            [&entry_name](const engine::platform::archive::entry &e) {
                return e.name == entry_name;
            });

        if (asset == entries.end()) {
            return false;
        }

        asset_paths.push_back(relative);

        payloads.push_back({relative, std::move(asset->bytes)});
    }

    return true;
}

/** Moves the imported document and its assets from the id they were packaged
    under to the name this library stores them as. */
void rewrite_imported_paths(data::script_document &imported,
                            std::vector<package_payload> &payloads,
                            const std::string &old_id,
                            const std::string &destination,
                            const std::string &old_map_id,
                            const std::string &new_map_id) {
    for (data::script_scene_entry &scene : imported.scenes) {
        for (data::script_line &line : scene.lines) {
            line.voice =
                data::rewrite_path_prefix(line.voice, "scripts/" + old_id + "/",
                                          "scripts/" + destination + "/");
        }
    }

    for (auto &payload : payloads) {
        payload.first =
            data::rewrite_path_prefix(payload.first, "scripts/" + old_id + "/",
                                      "scripts/" + destination + "/");

        if (!old_map_id.empty() && !new_map_id.empty()) {
            payload.first = data::rewrite_path_prefix(
                payload.first, "maps/" + old_map_id + "/",
                "maps/" + new_map_id + "/");
        }
    }
}

/** Stores the imported document under the name this library keeps it as, so the
    document, its asset paths and its map reference all carry the new name. */
void adopt_import_names(data::script_document &imported,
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

    rewrite_imported_paths(imported, payloads, old_id, destination, old_map_id,
                           new_map_id);
}

/** Writes the assets and the stored document into the staging directory; a
    failure leaves the caller to remove the whole directory. */
bool assemble_import(const std::string &temporary_dir,
                     const std::vector<package_payload> &payloads,
                     const data::script_document &imported,
                     const std::string &destination) {
    for (const package_payload &payload : payloads) {
        if (!write_bytes(
                engine::platform::file::join(temporary_dir, payload.first),
                payload.second)) {
            return false;
        }
    }

    const json stored = script_to_json(imported);
    const std::string stored_text = stored.dump(4);

    return write_bytes(
        engine::platform::file::join(temporary_dir,
                                     "scripts/" + destination + "/script.json"),
        std::vector<std::uint8_t>(stored_text.begin(), stored_text.end()));
}

/** Commits each staged file over its final path, keeping a rollback copy of
    every replaced file so a mid-way failure restores the previous library. */
bool commit_import(const data::store &data, const std::string &temporary_dir,
                   const std::vector<package_payload> &payloads,
                   const std::string &destination) {
    std::vector<pending_write> writes;
    writes.reserve(payloads.size() + 1U);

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
            if (engine::platform::file::exists(final_path)) {
                write.had_original = true;
                write.original = engine::platform::file::read(final_path);
            }
        } catch (const std::exception &) {
            committed = false;
            return;
        }

        std::vector<std::uint8_t> bytes;

        try {
            bytes = engine::platform::file::read(
                engine::platform::file::join(temporary_dir, relative));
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

    stage("scripts/" + destination + "/script.json");

    if (!committed) {
        rollback_writes(writes);
        return false;
    }

    return true;
}

} // namespace

package_result stage_script_import(const data::store &data,
                                   const std::string &package_path,
                                   data::script_document &document,
                                   std::string &imported_id) {
    std::vector<engine::platform::archive::entry> entries;
    json script_root;
    json map_root;
    json assets_root;

    if (!read_package_manifest(package_path, entries, script_root, map_root,
                               assets_root)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    data::script_document imported;

    if (!script_from_json(script_root, imported)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    const std::string destination = data::name_trim(imported.name);

    if (std::optional<package_result> invalid =
            validate_import_name(data, destination)) {
        return std::move(*invalid);
    }

    std::string old_map_id;
    std::string new_map_id;

    read_map_ids(map_root, old_map_id, new_map_id);

    if (!new_map_id.empty() && !data::name_usable(new_map_id)) {
        return fail_named(engine::i18n::key::packageErrorName, new_map_id);
    }

    std::vector<package_payload> payloads;

    if (!collect_import_assets(assets_root, entries, payloads)) {
        return fail(engine::i18n::key::scriptErrorInvalidPackage);
    }

    adopt_import_names(imported, payloads, destination, old_map_id, new_map_id);

    const std::string temporary_dir = engine::platform::file::join(
        data.user_dir(),
        ".manotetescript_import_" + engine::platform::file::random_token(16));

    if (!engine::platform::file::make_dir(temporary_dir)) {
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!assemble_import(temporary_dir, payloads, imported, destination)) {
        engine::platform::file::remove_tree(temporary_dir);
        return fail(engine::i18n::key::scriptErrorLoad);
    }

    if (!commit_import(data, temporary_dir, payloads, destination)) {
        engine::platform::file::remove_tree(temporary_dir);
        return fail(engine::i18n::key::scriptErrorSave);
    }

    engine::platform::file::remove_tree(temporary_dir);

    document = std::move(imported);
    imported_id = destination;

    package_result result;
    result.ok = true;
    return result;
}

package_result import_script(data::store &data, const std::string &package_path,
                             std::string &imported_id) {
    data::script_document imported;

    const package_result result =
        stage_script_import(data, package_path, imported, imported_id);

    if (result.ok) {
        data.scripts().push_back(std::move(imported));
    }

    return result;
}

} // namespace manotete::game::script
