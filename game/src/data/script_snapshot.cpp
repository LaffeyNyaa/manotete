#include "manotete/game/data/script_snapshot.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
namespace {
namespace file = engine::platform::file;
using json = nlohmann::ordered_json;

/// The characters a snapshot mirrors under `scripts/<script>/snapshot/`.
constexpr std::string_view snapshot_characters_folder = "characters";

/// The captured map's fixed folder; it is named for its role, not for the map
/// id, so a map rename moves no snapshot file.
constexpr std::string_view snapshot_map_folder = "map";

struct snapshot_io {
    static bool write_document_file(const std::string &path,
                                    std::string_view text);

    static void copy_snapshot_file(const store &data,
                                   const std::string &from_rel,
                                   const std::string &to_rel);

    static void copy_character_files(const store &data, const character &local,
                                     const std::string &prefix);

    static void copy_map_files(const store &data, const map &local,
                               const std::string &prefix);

    static bool merge_character_entry(character &captured,
                                      const character &local,
                                      const std::string &prefix);

    static bool merge_snapshot_characters(script_snapshot &merged,
                                          const std::vector<character> &library,
                                          const script_document &script,
                                          const std::string &prefix);

    static bool merge_snapshot_map(script_snapshot &merged,
                                   const script_document &script,
                                   const map *local_map,
                                   const std::string &prefix);

    static const character *find_character(const std::vector<character> &items,
                                           std::string_view id);

    static character *find_character(std::vector<character> &items,
                                     std::string_view id);
};

std::string snapshot_root(const script_document &script) {
    return "scripts/" + script.id + "/" + std::string(script_snapshot_folder);
}

std::string snapshot_character_prefix(const script_document &script,
                                      std::string_view id) {
    return snapshot_root(script) + "/" +
           std::string(snapshot_characters_folder) + "/" + std::string(id) +
           "/";
}

std::string local_character_prefix(const character &entry) {
    return "characters/" + entry.id + "/";
}

std::string local_map_prefix(const map &entry) {
    return "maps/" + entry.id + "/";
}

const character *
snapshot_io::find_character(const std::vector<character> &items,
                            std::string_view id) {
    const auto found = std::ranges::find_if(
        items, [&id](const character &entry) { return entry.id == id; });

    return found != items.end() ? &*found : nullptr;
}

character *snapshot_io::find_character(std::vector<character> &items,
                                       std::string_view id) {
    const auto found = std::ranges::find_if(
        items, [&id](const character &entry) { return entry.id == id; });

    return found != items.end() ? &*found : nullptr;
}

const map *find_map(const std::vector<map> &items, std::string_view id) {
    const auto found = std::ranges::find_if(
        items, [&id](const map &entry) { return entry.id == id; });

    return found != items.end() ? &*found : nullptr;
}

/// A captured entry counts as unchanged only when its whole document matches,
/// so the snapshot document json is the one comparison the merge trusts.
/// @param left Left edge in logical pixels.
/// @param right Right edge in logical pixels.
/// @return True when same character holds; false otherwise.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool same_character(const character &left, const character &right) {
    return model_json::character_to_json(left) ==
           model_json::character_to_json(right);
}

/// Writes one document file, creating its parent folders first; false when the
/// write fails, which leaves the previous copy standing.
/// @param path Game-form path using forward slashes.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
bool snapshot_io::write_document_file(const std::string &path,
                                      std::string_view text) {
    const std::string parent =
        file::file_io::native_path(path).parent_path().string();

    if (!parent.empty() && !file::file_io::make_dir(parent)) {
        return false;
    }

    try {
        file::file_io::write_text(path, text);
    } catch (const std::exception &) {
        return false;
    }

    return true;
}

/// Copies one snapshot file from its library source unless the copy already
/// sits there with the same size, so an every-edit save pays only a stat per
/// file. A same-size redraw of one sprite is left uncopied: the old image
/// stays until the file's size changes, which is the accepted price of never
/// hashing on every save.
/// @param data Store holding the in-memory library and its documents.
/// @param from_rel Read-only std::string borrowed for the call.
/// @param to_rel Read-only std::string borrowed for the call.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
void snapshot_io::copy_snapshot_file(const store &data,
                                     const std::string &from_rel,
                                     const std::string &to_rel) {
    if (from_rel.empty() || to_rel.empty() || from_rel == to_rel) {
        return;
    }

    const std::string from = data.path(from_rel);
    const std::string to = data.path(to_rel);

    const std::optional<std::size_t> from_size = file::file_io::size(from);

    if (!from_size.has_value() || *from_size == 0) {
        return;
    }

    const std::optional<std::size_t> to_size = file::file_io::size(to);

    if (to_size.has_value() && *to_size == *from_size) {
        return;
    }

    const std::string parent =
        file::file_io::native_path(to).parent_path().string();

    if (!parent.empty() && !file::file_io::make_dir(parent)) {
        return;
    }

    std::ignore =
        file::file_io::copy_stream({.source = from, .destination = to});
}

/// Captures a library character under the snapshot's own file prefix, so the
/// copy never follows later library folder moves.
/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @throws std::bad_alloc when allocating state or buffers.
character snapshot_character_from(const character &local,
                                  const std::string &prefix) {
    character captured = local;

    const std::string from = local_character_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    entity_paths::rewrite_character_paths(captured, prefixes);
    return captured;
}

/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @throws std::bad_alloc when allocating state or buffers.
map snapshot_map_from(const map &local, const std::string &prefix) {
    map captured = local;

    const std::string from = local_map_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    entity_paths::rewrite_map_paths(captured, prefixes);
    return captured;
}

/// @param local Library entity as currently stored, before capture.
/// @param track Read-only music_track borrowed for the call.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @throws std::bad_alloc when allocating state or buffers.
music_track snapshot_track_from(const map &local, const music_track &track,
                                const std::string &prefix) {
    music_track captured = track;

    const std::string from = local_map_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    captured.rel = rewrite_path_prefix(track.rel, prefixes);
    return captured;
}

/// Copies the library files one captured character stands for, keeping the
/// snapshot's copies in step with the entries the merge just refreshed.
/// @param data Store holding the in-memory library and its documents.
/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @throws std::bad_alloc when allocating state or buffers.
void snapshot_io::copy_character_files(const store &data,
                                       const character &local,
                                       const std::string &prefix) {
    const std::string from = local_character_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    snapshot_io::copy_snapshot_file(data, local.voice,
                                    rewrite_path_prefix(local.voice, prefixes));

    for (const expression &item : local.expressions) {
        snapshot_io::copy_snapshot_file(
            data, item.sprite, rewrite_path_prefix(item.sprite, prefixes));
    }

    for (const preset &item : local.presets) {
        snapshot_io::copy_snapshot_file(
            data, item.voice, rewrite_path_prefix(item.voice, prefixes));
    }
}

void snapshot_io::copy_map_files(const store &data, const map &local,
                                 const std::string &prefix) {
    const std::string from = local_map_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    snapshot_io::copy_snapshot_file(
        data, local.thumbnail, rewrite_path_prefix(local.thumbnail, prefixes));

    for (const scene &item : local.scenes) {
        snapshot_io::copy_snapshot_file(
            data, item.image, rewrite_path_prefix(item.image, prefixes));
    }

    for (const music_track &item : local.musics) {
        snapshot_io::copy_snapshot_file(
            data, item.rel, rewrite_path_prefix(item.rel, prefixes));
    }
}

/// The ids a script speaks with, in first-reference order: every staged
/// character and every speaker, deduplicated.
/// @param script Script document being edited or exported.
/// @return UTF-8 text produced by the call.
/// @throws std::bad_alloc when allocating state or buffers.
std::vector<std::string> referenced_ids(const script_document &script) {
    std::vector<std::string> ids;

    const auto note = [&ids](const std::string &id) {
        if (!id.empty() && std::ranges::find(ids, id) == ids.end()) {
            ids.push_back(id);
        }
    };

    for (const script_scene_entry &entry : script.scenes) {
        for (const script_line &line : entry.lines) {
            note(line.speaker);

            for (const script_actor &actor : line.actors) {
                note(actor.character_id);
            }
        }
    }

    return ids;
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
                             std::string(snapshot_characters_folder) + "/";

    const std::string from = data.path(base + rename.first);

    if (!file::file_io::is_directory(from)) {
        return true;
    }

    return rename_directory(from, data.path(base + rename.second));
}

void script_snapshot_io::script_snapshot_load(const store &data,
                                              script_document &script) {
    script.snapshot = {};

    const std::string root = data.path(snapshot_root(script));

    if (!script.map_id.empty()) {
        const std::optional<json> document = storage_detail::read_document(
            file::join({.directory = root, .name = snapshot_map_folder}),
            "map.json");

        if (document.has_value()) {
            map captured;

            if (storage_detail::map_from_json(*document, script.map_id,
                                              captured)) {
                script.snapshot.bound_map = std::move(captured);
            }
        }
    }

    const std::string characters_dir =
        file::join({.directory = root, .name = snapshot_characters_folder});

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

namespace {
/// Merges one captured character entry with its library copy, appending the
/// expressions the library no longer holds so a script still offers and
/// draws the ones it was written with; true when the entry changed.
/// @param captured Borrowed character supplied by the caller.
/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool snapshot_io::merge_character_entry(character &captured,
                                        const character &local,
                                        const std::string &prefix) {
    character updated = snapshot_character_from(local, prefix);

    for (const expression &old : captured.expressions) {
        const bool kept = std::ranges::any_of(
            updated.expressions,
            [&old](const expression &item) { return item.name == old.name; });

        if (!kept) {
            updated.expressions.push_back(old);
        }
    }

    if (same_character(updated, captured)) {
        return false;
    }

    captured = std::move(updated);
    return true;
}

/// Merges every referenced character into the snapshot; a character the
/// library lost keeps its captured copy untouched, so the script keeps its
/// name, colour and sprites. True when any entry changed.
/// @param merged Borrowed script_snapshot supplied by the caller.
/// @param library Read-only std::vector<character> borrowed for the call.
/// @param script Script document being edited or exported.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool snapshot_io::merge_snapshot_characters(
    script_snapshot &merged, const std::vector<character> &library,
    const script_document &script, const std::string &prefix) {
    bool changed = false;

    for (const std::string &id : referenced_ids(script)) {
        const character *local = snapshot_io::find_character(library, id);

        if (local == nullptr) {
            continue;
        }

        const std::string entry_prefix = prefix + id + "/";

        character *captured =
            snapshot_io::find_character(merged.characters, id);

        if (captured == nullptr) {
            merged.characters.push_back(
                snapshot_character_from(*local, entry_prefix));

            changed = true;
            continue;
        }

        changed =
            merge_character_entry(*captured, *local, entry_prefix) || changed;
    }

    return changed;
}

/// Merges the bound map: the scenes stay frozen so the stored map_scene
/// indices keep naming the same pictures, and only the music list follows
/// the library, adding new tracks without dropping ones the library
/// deleted. True when the snapshot's map changed.
/// @param merged Borrowed script_snapshot supplied by the caller.
/// @param script Script document being edited or exported.
/// @param local_map Borrowed map * pointer, or nullptr when absent.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool snapshot_io::merge_snapshot_map(script_snapshot &merged,
                                     const script_document &script,
                                     const map *local_map,
                                     const std::string &prefix) {
    if (script.map_id.empty()) {
        if (!merged.bound_map.has_value()) {
            return false;
        }

        merged.bound_map.reset();
        return true;
    }

    // A fresh binding or a rebound map captures the library map whole; a
    // map the library lost leaves no snapshot behind to freeze stale scenes
    // from.
    if (!merged.bound_map.has_value() ||
        merged.bound_map->id != script.map_id) {
        merged.bound_map =
            local_map != nullptr
                ? std::optional<map>(snapshot_map_from(*local_map, prefix))
                : std::nullopt;

        return true;
    }

    if (local_map == nullptr) {
        return false;
    }

    bool changed = false;

    for (const music_track &track : local_map->musics) {
        const bool known = std::ranges::any_of(
            merged.bound_map->musics,
            [&track](const music_track &item) { return item.id == track.id; });

        if (known) {
            continue;
        }

        merged.bound_map->musics.push_back(
            snapshot_track_from(*local_map, track, prefix));

        changed = true;
    }

    return changed;
}
} // namespace

bool script_snapshot_io::script_snapshot_sync(store &data,
                                              script_document &script) {
    script_snapshot merged = script.snapshot;

    const std::string character_prefix =
        snapshot_root(script) + "/" + std::string(snapshot_characters_folder) +
        "/";

    const std::string map_prefix =
        snapshot_root(script) + "/" + std::string(snapshot_map_folder) + "/";

    const map *local_map =
        script.map_id.empty() ? nullptr : find_map(data.maps(), script.map_id);

    // Both merges run unconditionally: a short-circuit here would leave a
    // fresh map binding uncaptured just because the cast also changed.
    const bool characters_changed = snapshot_io::merge_snapshot_characters(
        merged, data.characters(), script, character_prefix);

    const bool map_changed =
        snapshot_io::merge_snapshot_map(merged, script, local_map, map_prefix);

    const bool changed = characters_changed || map_changed;

    if (!changed) {
        return false;
    }

    script.snapshot = std::move(merged);

    for (const character &captured : script.snapshot.characters) {
        const character *local =
            snapshot_io::find_character(data.characters(), captured.id);

        if (local != nullptr) {
            snapshot_io::copy_character_files(
                data, *local, character_prefix + captured.id + "/");
        }
    }

    if (local_map != nullptr && script.snapshot.bound_map.has_value()) {
        snapshot_io::copy_map_files(data, *local_map, map_prefix);
    }

    return script_snapshot_io::script_snapshot_write(data, script);
}

bool script_snapshot_io::script_snapshot_write(const store &data,
                                               const script_document &script) {
    const std::string root = snapshot_root(script);

    bool written = true;

    for (const character &captured : script.snapshot.characters) {
        const std::string path =
            data.path(root + "/" + std::string(snapshot_characters_folder) +
                      "/" + captured.id + "/character.json");

        written = snapshot_io::write_document_file(
                      path, model_json::character_to_json(captured).dump(4)) &&
                  written;
    }

    if (script.map_id.empty()) {
        // The document no longer binds a map, so a leftover captured map.json
        // would resurrect it on the next load.
        std::ignore = file::file_io::remove(data.path(
            root + "/" + std::string(snapshot_map_folder) + "/map.json"));

        return written;
    }

    if (script.snapshot.bound_map.has_value()) {
        const std::string path = data.path(
            root + "/" + std::string(snapshot_map_folder) + "/map.json");

        written =
            snapshot_io::write_document_file(
                path,
                storage_detail::map_document_to_json(*script.snapshot.bound_map)
                    .dump(4)) &&
            written;
    }

    return written;
}

void script_snapshot_io::script_snapshot_rename_character(
    script_document &script, const id_pair &rename) {
    character *captured =
        snapshot_io::find_character(script.snapshot.characters, rename.first);

    if (captured == nullptr) {
        return;
    }

    const std::string from = snapshot_character_prefix(script, rename.first);
    const std::string to = snapshot_character_prefix(script, rename.second);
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
