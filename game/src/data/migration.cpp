#include "manotete/game/data/migration.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data {
namespace {
struct transaction;
struct folder_moves;

struct migration_io {
    static std::string unique_name(std::vector<std::string> &taken,
                                   const std::string &base);

    template <typename entity>
    static bool stage_folder_moves(store &data, transaction &journal,
                                   folder_moves &folders,
                                   const std::vector<entity> &items,
                                   const std::vector<std::string> &desired,
                                   const std::string &category);

    template <typename entity, typename renamer>
    static bool apply_renames(std::vector<entity> &items,
                              const std::vector<std::string> &desired,
                              renamer rename);

    static bool rename_character(store &data, character &item,
                                 const std::string &desired);

    static bool rename_map(store &data, map &item, const std::string &desired);

    static bool rename_script(store &data, script_document &item,
                              const std::string &desired,
                              const std::vector<id_pair> &characters,
                              const std::vector<id_pair> &maps);
};
} // namespace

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

std::string migration_io::unique_name(std::vector<std::string> &taken,
                                      const std::string &base) {
    std::string candidate = base;

    for (std::size_t suffix = 2; folded_taken(taken, name_folded(candidate));
         ++suffix) {
        candidate = suffixed(base, " " + std::to_string(suffix));
    }

    taken.push_back(name_folded(candidate));
    return candidate;
}

/// Moves every changed folder through a temporary name, so two entities that
/// swap names, or change only case, never collide on an existing folder.
struct folder_moves {
    bool stage(const std::string &from, const std::string &to) {
        entry item;
        item.from = from;
        item.to = to;
        item.temporary = engine::platform::file::file_io::temp_path(from);

        if (!engine::platform::file::file_io::rename(
                {.source = from, .destination = item.temporary})) {
            return false;
        }

        items.push_back(std::move(item));
        return true;
    }

    bool commit() {
        for (auto &item : items) {
            if (!engine::platform::file::file_io::rename(
                    {.source = item.temporary, .destination = item.to})) {
                return false;
            }

            item.committed = true;
        }

        return true;
    }

    /// @throws std::exception when a file or directory operation fails.
    void rollback() {
        for (auto &item : items | std::views::reverse) {
            if (item.committed) {
                engine::platform::file::file_io::rename(
                    {.source = item.to, .destination = item.temporary});
            }

            engine::platform::file::file_io::rename(
                {.source = item.temporary, .destination = item.from});
        }

        items.clear();
    }

    struct entry {
        std::string from;
        std::string temporary;
        std::string to;
        bool committed = false;
    };

    std::vector<entry> items;
};

struct transaction {
    explicit transaction(store &data)
        : characters(data.characters()), maps(data.maps()),
          scripts(data.scripts()) {}

    folder_moves &folders() { return moved_folders; }

    /// @param data Store holding the in-memory library and its documents.
    /// @throws std::exception when a called operation fails or allocates.
    void rollback(store &data) {
        moved_folders.rollback();

        data.characters() = std::move(characters);
        data.maps() = std::move(maps);
        data.scripts() = std::move(scripts);

        for (const character &item : data.characters()) {
            std::ignore = data.character_save(item);
        }

        for (const map &item : data.maps()) {
            std::ignore = data.map_save(item);
        }

        for (const script_document &item : data.scripts()) {
            std::ignore = data.script_save(item);
        }
    }

    std::vector<character> characters;
    std::vector<map> maps;
    std::vector<script_document> scripts;
    folder_moves moved_folders;
};

struct rename_plan {
    std::vector<std::string> desired;
    std::vector<id_pair> changed;
};

template <typename entity>
rename_plan plan_names(const std::vector<entity> &items,
                       const std::string &fallback) {
    std::vector<std::string> taken;
    rename_plan plan;
    plan.desired.reserve(items.size());

    for (const entity &item : items) {
        plan.desired.push_back(migration_io::unique_name(
            taken,
            name_repair(item.name.empty() ? item.id : item.name, fallback)));
    }

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (plan.desired.at(index) != items.at(index).id) {
            plan.changed.emplace_back(items.at(index).id,
                                      plan.desired.at(index));
        }
    }

    return plan;
}

template <typename entity>
bool name_dirty(const entity &item, const std::string &desired) {
    return item.id != desired || item.name != desired;
}

template <typename entity>
bool any_dirty(const std::vector<entity> &items,
               const std::vector<std::string> &desired) {
    for (std::size_t index = 0; index < items.size(); ++index) {
        if (name_dirty(items.at(index), desired.at(index))) {
            return true;
        }
    }

    return false;
}

/// Queues the folder renames the plan implies; a failing stage rolls the
/// whole journal back so no half-renamed library survives.
/// @param data Store holding the in-memory library and its documents.
/// @param journal Borrowed transaction supplied by the caller.
/// @param folders Borrowed folder_moves supplied by the caller.
/// @param items Read-only std::vector<entity> borrowed for the call.
/// @param desired Read-only std::vector<std::string> borrowed for the call.
/// @param category Read-only std::string borrowed for the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
template <typename entity>
bool migration_io::stage_folder_moves(store &data, transaction &journal,
                                      folder_moves &folders,
                                      const std::vector<entity> &items,
                                      const std::vector<std::string> &desired,
                                      const std::string &category) {
    for (std::size_t index = 0; index < items.size(); ++index) {
        const entity &item = items.at(index);

        if (!name_dirty(item, desired.at(index)) ||
            item.id == desired.at(index)) {
            continue;
        }

        if (!folders.stage(data.path(category + "/" + item.id),
                           data.path(category + "/" + desired.at(index)))) {
            journal.rollback(data);
            return false;
        }
    }

    return true;
}

template <typename entity, typename renamer>
bool migration_io::apply_renames(std::vector<entity> &items,
                                 const std::vector<std::string> &desired,
                                 renamer rename) {
    bool saved = true;

    for (std::size_t index = 0; index < items.size(); ++index) {
        if (!name_dirty(items.at(index), desired.at(index))) {
            continue;
        }

        saved = rename(items.at(index), desired.at(index)) && saved;
    }

    return saved;
}

bool migration_io::rename_character(store &data, character &item,
                                    const std::string &desired) {
    if (item.id != desired) {
        const id_pair rename{item.id, desired};
        entity_paths::rewrite_character_paths(item, rename);
        item.id = desired;
    }

    item.name = desired;
    return data.character_save(item);
}

bool migration_io::rename_map(store &data, map &item,
                              const std::string &desired) {
    if (item.id != desired) {
        const id_pair rename{item.id, desired};
        entity_paths::rewrite_map_paths(item, rename);
        item.id = desired;
    }

    item.name = desired;
    return data.map_save(item);
}

/// A script persists when either its own name moved or a character or map it
/// references did. The snapshot follows the same renames, moving its captured
/// character folders before their documents, so a failed move keeps the entry
/// and its files together under the old id.
/// @param data Store holding the in-memory library and its documents.
/// @param item Single element of the caller's collection, borrowed for the
/// call.
/// @param desired Read-only std::string borrowed for the call.
/// @param characters Read-only std::vector<id_pair> borrowed for the call.
/// @param maps Read-only std::vector<id_pair> borrowed for the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool migration_io::rename_script(store &data, script_document &item,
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

    if (!references && !snapshot_moved && !name_dirty(item, desired)) {
        return true;
    }

    if (item.id != desired) {
        entity_paths::rewrite_script_voice_paths(item, {item.id, desired});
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
} // namespace

startup_renames store::migrate_store(store &data) {
    const rename_plan character_plan = plan_names(
        data.characters(),
        std::string(engine::i18n::tr(engine::i18n::key::characterNew)));

    const rename_plan map_plan = plan_names(
        data.maps(), std::string(engine::i18n::tr(engine::i18n::key::mapNew)));

    const rename_plan script_plan =
        plan_names(data.scripts(),
                   std::string(engine::i18n::tr(engine::i18n::key::scriptNew)));

    const bool dirty = any_dirty(data.characters(), character_plan.desired) ||
                       any_dirty(data.maps(), map_plan.desired) ||
                       any_dirty(data.scripts(), script_plan.desired);

    if (!dirty) {
        return {};
    }

    transaction journal(data);
    folder_moves &folders = journal.folders();

    if (!migration_io::stage_folder_moves(
            data, journal, folders, data.characters(), character_plan.desired,
            "characters") ||
        !migration_io::stage_folder_moves(data, journal, folders, data.maps(),
                                          map_plan.desired, "maps") ||
        !migration_io::stage_folder_moves(data, journal, folders,
                                          data.scripts(), script_plan.desired,
                                          "scripts")) {
        return {};
    }

    if (!folders.commit()) {
        journal.rollback(data);
        return {};
    }

    bool saved = migration_io::apply_renames(
        data.characters(), character_plan.desired,
        [&](character &item, const std::string &name) {
            return migration_io::rename_character(data, item, name);
        });

    saved = migration_io::apply_renames(
                data.maps(), map_plan.desired,
                [&](map &item, const std::string &name) {
                    return migration_io::rename_map(data, item, name);
                }) &&
            saved;

    // Reference rewrites run over every script, not only the renamed ones.
    for (std::size_t index = 0; index < data.scripts().size(); ++index) {
        script_document &item = data.scripts().at(index);

        saved = migration_io::rename_script(
                    data, item, script_plan.desired.at(index),
                    character_plan.changed, map_plan.changed) &&
                saved;
    }

    if (!saved) {
        journal.rollback(data);
        return {};
    }

    startup_renames renames;
    renames.characters = character_plan.changed;
    return renames;
}
} // namespace manotete::game::data
