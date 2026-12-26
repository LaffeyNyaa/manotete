#include "manotete/game/data/snapshot_files.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"

namespace manotete::game::data::detail {
namespace {
namespace file = engine::platform::file;

std::string local_character_prefix(const character &entry) {
    return "characters/" + entry.id + "/";
}

std::string local_map_prefix(const map &entry) {
    return "maps/" + entry.id + "/";
}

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

/// A captured entry counts as unchanged only when its whole document matches,
/// so the snapshot document json is the one comparison the merge trusts.
/// @param left Captured entry held by the snapshot.
/// @param right Freshly captured library entry.
/// @return True when both serialize to the same document.
/// @throws std::bad_alloc when a document or buffer grows.
bool same_character(const character &left, const character &right) {
    return model_json::character_to_json(left) ==
           model_json::character_to_json(right);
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

struct snapshot_files::impl {
    static void copy_snapshot_file(const store &data,
                                   const std::string &from_rel,
                                   const std::string &to_rel);

    /// Merges one captured character entry with its library copy, appending the
    /// expressions the library no longer holds so a script still offers and
    /// draws the ones it was written with; true when the entry changed.
    /// @param captured Borrowed character supplied by the caller.
    /// @param local Library entity as currently stored, before capture.
    /// @param prefix Snapshot file prefix distinguishing captured copies.
    /// @return True when the entry changed.
    /// @throws std::bad_alloc when allocating state or buffers.
    static bool merge_character_entry(character &captured,
                                      const character &local,
                                      const std::string &prefix);
};

std::string snapshot_files::root(const script_document &script) {
    return "scripts/" + script.id + "/" + std::string(script_snapshot_folder);
}

std::string snapshot_files::character_prefix(const script_document &script,
                                             std::string_view id) {
    return root(script) + "/" + std::string(snapshot_characters_folder) + "/" +
           std::string(id) + "/";
}

const character *
snapshot_files::find_character(const std::vector<character> &items,
                               std::string_view id) {
    const auto found = std::ranges::find_if(
        items, [&id](const character &entry) { return entry.id == id; });

    return found != items.end() ? &*found : nullptr;
}

character *snapshot_files::find_character(std::vector<character> &items,
                                          std::string_view id) {
    const auto found = std::ranges::find_if(
        items, [&id](const character &entry) { return entry.id == id; });

    return found != items.end() ? &*found : nullptr;
}

/// Writes one document file, creating its parent folders first; false when the
/// write fails, which leaves the previous copy standing.
/// @param path Game-form path using forward slashes.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating a path or buffer.
bool snapshot_files::write_document_file(const std::string &path,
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
/// sits there with the same size, so an every-edit save pays only a stat plus
/// the copy it skips for. A same-size redraw of one sprite is left uncopied:
/// the old image stays until the file's size changes, which is the accepted
/// price of never hashing on every save.
/// @param data Store holding the in-memory library and its documents.
/// @param from_rel Read-only std::string borrowed for the call.
/// @param to_rel Read-only std::string borrowed for the call.
/// @throws std::bad_alloc when allocating a path or buffer.
void snapshot_files::impl::copy_snapshot_file(const store &data,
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

void snapshot_files::copy_character_files(const store &data,
                                          const character &local,
                                          const std::string &prefix) {
    const std::string from = local_character_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    impl::copy_snapshot_file(data, local.voice,
                             rewrite_path_prefix(local.voice, prefixes));

    for (const expression &item : local.expressions) {
        impl::copy_snapshot_file(data, item.sprite,
                                 rewrite_path_prefix(item.sprite, prefixes));
    }

    for (const preset &item : local.presets) {
        impl::copy_snapshot_file(data, item.voice,
                                 rewrite_path_prefix(item.voice, prefixes));
    }
}

void snapshot_files::copy_map_files(const store &data, const map &local,
                                    const std::string &prefix) {
    const std::string from = local_map_prefix(local);
    const path_prefix_pair prefixes{.from = from, .to = prefix};

    impl::copy_snapshot_file(data, local.thumbnail,
                             rewrite_path_prefix(local.thumbnail, prefixes));

    for (const scene &item : local.scenes) {
        impl::copy_snapshot_file(data, item.image,
                                 rewrite_path_prefix(item.image, prefixes));
    }

    for (const music_track &item : local.musics) {
        impl::copy_snapshot_file(data, item.rel,
                                 rewrite_path_prefix(item.rel, prefixes));
    }
}

bool snapshot_files::impl::merge_character_entry(character &captured,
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

bool snapshot_files::merge_snapshot_characters(
    script_snapshot &merged, const std::vector<character> &library,
    const script_document &script, const std::string &prefix) {
    bool changed = false;

    for (const std::string &id : referenced_ids(script)) {
        const character *local = find_character(library, id);

        if (local == nullptr) {
            continue;
        }

        const std::string entry_prefix = prefix + id + "/";

        character *captured = find_character(merged.characters, id);

        if (captured == nullptr) {
            merged.characters.push_back(
                snapshot_character_from(*local, entry_prefix));

            changed = true;
            continue;
        }

        changed =
            impl::merge_character_entry(*captured, *local, entry_prefix) ||
            changed;
    }

    return changed;
}

bool snapshot_files::merge_snapshot_map(script_snapshot &merged,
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

    // A fresh binding or a rebound map captures the library map whole; a map
    // the library lost leaves no snapshot behind to freeze stale scenes from.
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
} // namespace manotete::game::data::detail
