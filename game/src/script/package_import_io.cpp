#include "manotete/game/script/package_import_io.h"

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
void package_import_io::rollback_writes(std::vector<pending_write> &writes) {
    for (auto &item : writes | std::views::reverse) {
        if (item.had_original) {
            try {
                engine::platform::file::file_io::write_atomic(
                    item.path, item.original.data(), item.original.size());
            } catch (const std::exception &error) {
                // The engine already reported this restore, and the
                // remaining files still need theirs, so the rollback keeps
                // going.
                engine::core::log_warning(engine::i18n::key::logFileWriteFailed,
                                          item.path.c_str(), error.what());
            }
        } else {
            engine::platform::file::file_io::remove(item.path);
        }
    }
}

bool package_import_io::read_package_manifest(
    const data::store &data, const std::string &package_path,
    std::vector<engine::platform::archive::entry> &entries,
    package_import_io::manifest_parts &parts) {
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

std::optional<package_result>
package_import_io::validate_import_name(const data::store &data,
                                        const std::string &destination) {
    if (destination.empty()) {
        return fail(engine::i18n::key::errNameEmpty);
    }

    if (!data::name_usable(destination)) {
        return fail_named(engine::i18n::key::packageErrorName, destination);
    }

    const bool taken =
        !data::script_name_available(data, destination) ||
        engine::platform::file::file_io::exists(engine::platform::file::join({
            .directory = data.user_dir(),
            .name = "scripts/" + destination,
        }));

    if (taken) {
        return fail(engine::i18n::key::scriptErrorNameTaken);
    }

    return std::nullopt;
}

package_import_io::imported_map_ids
package_import_io::read_map_ids(const nlohmann::ordered_json &map_root) {
    package_import_io::imported_map_ids ids;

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

bool package_import_io::collect_import_assets(
    const nlohmann::ordered_json &assets_root,
    std::vector<engine::platform::archive::entry> &entries,
    std::vector<package_import_io::package_payload> &payloads) {
    std::vector<std::string> asset_paths;

    for (const json &item : assets_root) {
        if (!item.is_string()) {
            return false;
        }

        const std::string relative = item.get<std::string>();

        if (!engine::platform::archive::archive_io::safe_relative(relative)) {
            return false;
        }

        if (std::ranges::find(asset_paths, relative) != asset_paths.end()) {
            continue;
        }

        const std::string entry_name = std::string(asset_prefix) + relative;

        const auto asset = std::ranges::find_if(
            entries, [&entry_name](const engine::platform::archive::entry &e) {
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

bool package_import_io::collect_tree_payloads(
    const std::vector<engine::platform::archive::entry> &entries,
    std::vector<package_import_io::package_payload> &payloads) {
    std::vector<std::string> seen;

    for (const engine::platform::archive::entry &item : entries) {
        const std::string_view prefix = data_prefix;

        if (!item.name.starts_with(prefix)) {
            continue;
        }

        const std::string relative = item.name.substr(prefix.size());

        if (!engine::platform::archive::archive_io::safe_relative(relative)) {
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

bool package_import_io::rewrite_imported_paths(
    data::script_document &imported,
    std::vector<package_import_io::package_payload> &payloads,
    const std::string &old_id, const std::string &destination,
    const std::string &old_map_id, const std::string &new_map_id) {
    // Both ids become path prefixes below, so a packaged id that is itself a
    // path could steer the rewrite outside the script folder; the id must name
    // one folder and nothing else.
    if (!old_id.empty() && !data::id_usable(old_id)) {
        return false;
    }

    if (!old_map_id.empty() && !data::id_usable(old_map_id)) {
        return false;
    }

    if (!new_map_id.empty() && !data::id_usable(new_map_id)) {
        return false;
    }

    const std::string script_from = "scripts/" + old_id + "/";
    const std::string script_to = "scripts/" + destination + "/";

    const data::path_prefix_pair script_prefixes{
        .from = script_from,
        .to = script_to,
    };

    for (data::script_scene_entry &scene : imported.scenes) {
        for (data::script_line &line : scene.lines) {
            line.voice = data::rewrite_path_prefix(line.voice, script_prefixes);

            // A voice the package never staged under the script's own root
            // would resolve outside the library once imported, so the import
            // refuses it instead of leaving a path this machine would read.
            if (!line.voice.empty() &&
                !engine::platform::archive::archive_io::safe_relative(
                    line.voice)) {
                return false;
            }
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

        if (!engine::platform::archive::archive_io::safe_relative(
                payload.first)) {
            return false;
        }
    }

    return true;
}

bool package_import_io::adopt_import_names(
    data::script_document &imported,
    std::vector<package_import_io::package_payload> &payloads,
    const std::string &destination, const std::string &old_map_id,
    const std::string &new_map_id) {
    const std::string old_id = imported.id;

    imported.id = destination;
    imported.name = destination;

    if (!old_map_id.empty() && !new_map_id.empty() &&
        imported.map_id == old_map_id) {
        imported.map_id = new_map_id;
    }

    return package_import_io::rewrite_imported_paths(
        imported, payloads, old_id, destination, old_map_id, new_map_id);
}

void package_import_io::rewrite_snapshot_payloads(
    std::vector<package_import_io::package_payload> &payloads,
    const std::string &destination, const std::string &old_id) {
    const std::string script_from = "scripts/" + old_id + "/";
    const std::string script_to = "scripts/" + destination + "/";

    const data::path_prefix_pair prefixes{
        .from = script_from,
        .to = script_to,
    };

    const std::string characters =
        "scripts/" + destination + "/snapshot/characters/";

    for (package_import_io::package_payload &payload : payloads) {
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
            root = json::parse(payload.second.begin(), payload.second.end());
        } catch (const std::exception &) {
            continue;
        }

        if (!data::script_snapshot_io::script_snapshot_rewrite_character_json(
                root, id, prefixes)) {
            continue;
        }

        const std::string text = root.dump(4);
        payload.second.assign(text.begin(), text.end());
    }

    const std::string map_document =
        "scripts/" + destination + "/snapshot/map/map.json";

    for (package_import_io::package_payload &payload : payloads) {
        if (payload.first != map_document) {
            continue;
        }

        json root;

        try {
            root = json::parse(payload.second.begin(), payload.second.end());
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

bool package_import_io::assemble_import(
    const std::string &temporary_dir,
    const std::vector<package_import_io::package_payload> &payloads,
    const data::script_document &imported, const std::string &destination) {
    bool has_document = false;

    for (const package_import_io::package_payload &payload : payloads) {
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

bool package_import_io::commit_import(
    const data::store &data, const std::string &temporary_dir,
    const std::vector<package_import_io::package_payload> &payloads,
    const std::string &destination) {
    std::vector<pending_write> writes;
    writes.reserve(payloads.size() + 1U);

    const std::string document_rel = "scripts/" + destination + "/script.json";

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

    for (const package_import_io::package_payload &payload : payloads) {
        stage(payload.first);
    }

    if (std::ranges::find_if(
            payloads,
            [&document_rel](const package_import_io::package_payload &payload) {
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
} // namespace manotete::game::script
