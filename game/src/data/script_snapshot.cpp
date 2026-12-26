#include "manotete/game/data/script_snapshot.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/snapshot_files.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
namespace {
namespace file = engine::platform::file;
using json = nlohmann::ordered_json;

const map *find_map(const std::vector<map> &items, std::string_view id) {
    const auto found = std::ranges::find(items, id, &map::id);
    return found != items.end() ? &*found : nullptr;
}
} // namespace

bool script_snapshot_io::script_snapshot_has_character(
    const script_document &script, std::string_view id) {
    return std::ranges::any_of(
        script.snapshot.characters,
        [&id](const character &entry) { return entry.id == id; });
}

bool script_snapshot_io::script_snapshot_rename_character_folder(
    const store &data, std::string_view script_id, const id_pair &rename) {
    const std::string base = "scripts/" + std::string(script_id) + "/" +
                             std::string(script_snapshot_folder) + "/" +
                             std::string(detail::snapshot_characters_folder) +
                             "/";

    const std::string from = data.path(base + rename.first);

    if (!file::file_io::is_directory(from)) {
        return true;
    }

    return rename_directory(from, data.path(base + rename.second));
}

void script_snapshot_io::script_snapshot_load(const store &data,
                                              script_document &script) {
    script.snapshot = {};

    const std::string root = data.path(detail::snapshot_files::root(script));

    if (!script.map_id.empty()) {
        const std::optional<json> document = storage_detail::read_document(
            file::join(
                {.directory = root, .name = detail::snapshot_map_folder}),
            "map.json");

        if (document.has_value()) {
            map captured;

            if (storage_detail::map_from_json(*document, script.map_id,
                                              captured)) {
                script.snapshot.bound_map = std::move(captured);
            }
        }
    }

    const std::string characters_dir = file::join(
        {.directory = root, .name = detail::snapshot_characters_folder});

    for (const std::string &entry : file::file_io::entries(
             characters_dir, "*", file::entry_filter::Directories)) {
        const std::optional<json> document = storage_detail::read_document(
            file::join({.directory = characters_dir, .name = entry}),
            "character.json");

        if (!document.has_value()) {
            continue;
        }

        character captured;

        if (storage_detail::character_from_json(*document, entry, captured)) {
            script.snapshot.characters.push_back(std::move(captured));
        }
    }
}

bool script_snapshot_io::script_snapshot_sync(store &data,
                                              script_document &script) {
    script_snapshot merged = script.snapshot;

    const std::string character_prefix =
        detail::snapshot_files::root(script) + "/" +
        std::string(detail::snapshot_characters_folder) + "/";

    const std::string map_prefix = detail::snapshot_files::root(script) + "/" +
                                   std::string(detail::snapshot_map_folder) +
                                   "/";

    const map *local_map =
        script.map_id.empty() ? nullptr : find_map(data.maps(), script.map_id);

    // Both merges run unconditionally: a short-circuit here would leave a
    // fresh map binding uncaptured just because the cast also changed.
    const bool characters_changed =
        detail::snapshot_files::merge_snapshot_characters(
            merged, data.characters(), script, character_prefix);

    const bool map_changed = detail::snapshot_files::merge_snapshot_map(
        merged, script, local_map, map_prefix);

    const bool changed = characters_changed || map_changed;

    if (!changed) {
        return false;
    }

    script.snapshot = std::move(merged);

    for (const character &captured : script.snapshot.characters) {
        const character *local = detail::snapshot_files::find_character(
            data.characters(), captured.id);

        if (local != nullptr) {
            detail::snapshot_files::copy_character_files(
                data, *local, character_prefix + captured.id + "/");
        }
    }

    if (local_map != nullptr && script.snapshot.bound_map.has_value()) {
        detail::snapshot_files::copy_map_files(data, *local_map, map_prefix);
    }

    return script_snapshot_io::script_snapshot_write(data, script);
}

bool script_snapshot_io::script_snapshot_write(const store &data,
                                               const script_document &script) {
    const std::string root = detail::snapshot_files::root(script);

    bool written = true;

    for (const character &captured : script.snapshot.characters) {
        const std::string path = data.path(
            root + "/" + std::string(detail::snapshot_characters_folder) + "/" +
            captured.id + "/character.json");

        written = detail::snapshot_files::write_document_file(
                      path, model_json::character_to_json(captured).dump(4)) &&
                  written;
    }

    if (script.map_id.empty()) {
        // The document no longer binds a map, so a leftover captured map.json
        // would resurrect it on the next load.
        std::ignore = file::file_io::remove(
            data.path(root + "/" + std::string(detail::snapshot_map_folder) +
                      "/map.json"));

        return written;
    }

    if (script.snapshot.bound_map.has_value()) {
        const std::string path =
            data.path(root + "/" + std::string(detail::snapshot_map_folder) +
                      "/map.json");

        written =
            detail::snapshot_files::write_document_file(
                path,
                storage_detail::map_document_to_json(*script.snapshot.bound_map)
                    .dump(4)) &&
            written;
    }

    return written;
}

void script_snapshot_io::script_snapshot_rename_character(
    script_document &script, const id_pair &rename) {
    character *captured = detail::snapshot_files::find_character(
        script.snapshot.characters, rename.first);

    if (captured == nullptr) {
        return;
    }

    const std::string from =
        detail::snapshot_files::character_prefix(script, rename.first);

    const std::string to =
        detail::snapshot_files::character_prefix(script, rename.second);

    const path_prefix_pair prefixes{.from = from, .to = to};

    entity_paths::rewrite_character_paths(*captured, prefixes);
    captured->id = rename.second;
}

void script_snapshot_io::script_snapshot_rename_map(script_document &script,
                                                    const id_pair &rename) {
    if (script.snapshot.bound_map.has_value() &&
        script.snapshot.bound_map->id == rename.first) {
        script.snapshot.bound_map->id = rename.second;
    }
}

bool script_snapshot_io::script_snapshot_rewrite_character_json(
    json &root, std::string_view id, const path_prefix_pair &prefixes) {
    character captured;

    if (!storage_detail::character_from_json(root, id, captured)) {
        return false;
    }

    entity_paths::rewrite_character_paths(captured, prefixes);
    root = model_json::character_to_json(captured);
    return true;
}

bool script_snapshot_io::script_snapshot_rewrite_map_json(
    json &root, const path_prefix_pair &prefixes) {
    std::string stored_id;

    if (const auto field = root.find("id");
        field != root.end() && field->is_string()) {
        stored_id = field->get<std::string>();
    }

    map captured;

    if (!storage_detail::map_from_json(root, stored_id, captured)) {
        return false;
    }

    entity_paths::rewrite_map_paths(captured, prefixes);
    root = storage_detail::map_document_to_json(captured);
    return true;
}
} // namespace manotete::game::data
