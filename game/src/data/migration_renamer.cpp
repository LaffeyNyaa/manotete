#include "manotete/game/data/migration_renamer.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <tuple>
#include <vector>

#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data::detail {
namespace {
bool folded_taken(const std::vector<std::string> &taken,
                  const std::string &folded) {
    return std::ranges::find(taken, folded) != taken.end();
}

std::string suffixed(const std::string &base, const std::string &tail) {
    std::string candidate = name_fit(base, tail.size());

    while (!candidate.empty() &&
           (candidate.back() == '.' || candidate.back() == ' ')) {
        candidate.pop_back();
    }

    candidate += tail;
    return candidate;
}
} // namespace

std::string migration_renamer::unique_name(std::vector<std::string> &taken,
                                           const std::string &base) {
    std::string candidate = base;

    for (std::size_t suffix = 2; folded_taken(taken, name_folded(candidate));
         ++suffix) {
        candidate = suffixed(base, " " + std::to_string(suffix));
    }

    taken.push_back(name_folded(candidate));
    return candidate;
}

bool migration_renamer::rename_character(store &data, character &item,
                                         const std::string &desired) {
    if (item.id != desired) {
        const id_pair rename{item.id, desired};
        entity_paths::rewrite_character_paths(item, rename);
        item.id = desired;
    }

    item.name = desired;
    return data.character_save(item);
}

bool migration_renamer::rename_map(store &data, map &item,
                                   const std::string &desired) {
    if (item.id != desired) {
        const id_pair rename{item.id, desired};
        entity_paths::rewrite_map_paths(item, rename);
        item.id = desired;
    }

    item.name = desired;
    return data.map_save(item);
}

bool migration_renamer::rename_script(store &data, script_document &item,
                                      const std::string &desired,
                                      const std::vector<id_pair> &characters,
                                      const std::vector<id_pair> &maps) {
    const bool references =
        entity_paths::rewrite_script_references(item, characters, maps);

    bool snapshot_moved = false;

    for (const id_pair &pair : characters) {
        if (!script_snapshot_io::script_snapshot_has_character(item,
                                                               pair.first)) {
            continue;
        }

        if (!script_snapshot_io::script_snapshot_rename_character_folder(
                data, desired, pair)) {
            return false;
        }

        script_snapshot_io::script_snapshot_rename_character(item, pair);
        snapshot_moved = true;
    }

    for (const id_pair &pair : maps) {
        const bool held = item.snapshot.bound_map.has_value() &&
                          item.snapshot.bound_map->id == pair.first;

        script_snapshot_io::script_snapshot_rename_map(item, pair);
        snapshot_moved = snapshot_moved || held;
    }

    if (!references && !snapshot_moved && !name_changed(item, desired)) {
        return true;
    }

    if (item.id != desired) {
        const id_pair rename{item.id, desired};
        entity_paths::rewrite_script_voice_paths(item, rename);
        item.id = desired;
    }

    item.name = desired;

    // The sidecar documents follow the rewritten paths; the const save below
    // covers only script.json, so a migration must not re-merge the library
    // into the snapshot either.
    std::ignore = script_snapshot_io::script_snapshot_write(data, item);

    const script_document &stored = item;
    return data.script_save(stored);
}
} // namespace manotete::game::data::detail
