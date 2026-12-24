#include "manotete/game/data/rename.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data {
namespace {
struct rename_ids;

struct rename_io {
    static bool save_script_renames(store &data, const id_pair &rename,
                                    bool characters);

    static void restore_scripts(store &data,
                                const std::vector<script_document> &scripts);

    template <typename entity, typename rewrite_paths_fn,
              typename save_entity_fn, typename cascade_scripts_fn,
              typename move_directory_back_fn>
    static std::string_view commit_rename(
        store &data, entity &target, const entity &original,
        const std::vector<script_document> &scripts, const rename_ids &ids,
        rewrite_paths_fn rewrite_paths, save_entity_fn save_entity,
        cascade_scripts_fn cascade_scripts, move_directory_back_fn move_back);
};
} // namespace

namespace {
namespace key = engine::i18n::key;

std::string_view validate_name(const std::string &value) {
    if (value.empty()) {
        return key::errNameEmpty;
    }

    if (!name_usable(value)) {
        return key::errNameInvalid;
    }

    return {};
}

/// Rewrites and saves every script that refers to a renamed character or map;
/// false when any script save failed.
/// @param data Store holding the in-memory library and its documents.
/// @param rename Read-only id_pair borrowed for the call.
/// @param characters True when the rename cascades to character references.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool rename_io::save_script_renames(store &data, const id_pair &rename,
                                    bool characters) {
    const std::vector<id_pair> renames{rename};
    bool saved = true;

    for (script_document &script : data.scripts()) {
        bool changed = false;

        if (characters) {
            if (script_snapshot_io::script_snapshot_has_character(
                    script, rename.first)) {
                // The folder moves first: a failed move leaves the entry and
                // its files under the old id instead of a half-moved pair.
                if (!script_snapshot_io::
                        script_snapshot_rename_character_folder(data, script.id,
                                                                rename)) {
                    saved = false;
                    continue;
                }

                script_snapshot_io::script_snapshot_rename_character(script,
                                                                     rename);

                changed = true;
            }

            changed =
                entity_paths::rewrite_script_references(script, renames, {}) ||
                changed;
        } else {
            script_snapshot_io::script_snapshot_rename_map(script, rename);

            changed =
                entity_paths::rewrite_script_references(script, {}, renames) ||
                changed;
        }

        if (!changed) {
            continue;
        }

        // The sidecar documents follow the rewritten entries; the const save
        // below covers only script.json, so a rename never re-merges the
        // library into the snapshot.
        std::ignore = script_snapshot_io::script_snapshot_write(data, script);

        const script_document &stored = script;
        saved = data.script_save(stored) && saved;
    }

    return saved;
}

/// @param data Store holding the in-memory library and its documents.
/// @param scripts Pre-edit script snapshots used to restore state.
/// @throws std::bad_alloc when allocating state or buffers.
void rename_io::restore_scripts(store &data,
                                const std::vector<script_document> &scripts) {
    data.scripts() = scripts;

    for (const script_document &script : data.scripts()) {
        std::ignore = data.script_save(script);
    }
}

/// The identity an entity rename moves between; `cascades` marks a rename
/// whose id change must follow through to the scripts referring to it.
struct rename_ids {
    std::string_view old_id;
    std::string_view new_id;
    bool moved = false;
    bool cascades = false;
};

/// The transaction every entity rename shares: re-point and save the target,
/// cascade into the scripts when the folder moved, and on any failed save put
/// the folder, the entity and every script back where they were.
/// @param data Store holding the in-memory library and its documents.
/// @param target Destination selected by the current layout or request.
/// @param original State before the operation, kept for rollback.
/// @param scripts Pre-edit script snapshots used to restore state.
/// @param ids Read-only rename_ids borrowed for the call.
/// @param rewrite_paths Borrowed rewrite_paths_fn supplied by the caller.
/// @param save_entity Borrowed save_entity_fn supplied by the caller.
/// @param cascade_scripts Borrowed cascade_scripts_fn supplied by the caller.
/// @param move_back Borrowed move_directory_back_fn supplied by the caller.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
/// @throws std::bad_alloc when allocating state or buffers.
template <typename entity, typename rewrite_paths_fn, typename save_entity_fn,
          typename cascade_scripts_fn, typename move_directory_back_fn>
std::string_view rename_io::commit_rename(
    store &data, entity &target, const entity &original,
    const std::vector<script_document> &scripts, const rename_ids &ids,
    rewrite_paths_fn rewrite_paths, save_entity_fn save_entity,
    cascade_scripts_fn cascade_scripts, move_directory_back_fn move_back) {
    const id_pair rename{std::string(ids.old_id), std::string(ids.new_id)};

    if (ids.moved) {
        rewrite_paths(target, rename);
        target.id = rename.second;
    }

    target.name = rename.second;

    bool saved = save_entity(target);

    if (ids.moved && ids.cascades) {
        saved = cascade_scripts(rename) && saved;
    }

    if (saved) {
        return {};
    }

    if (ids.moved) {
        move_back();
    }

    target = original;
    std::ignore = save_entity(original);

    if (ids.moved && ids.cascades) {
        rename_io::restore_scripts(data, scripts);
    }

    return key::errRenameFailed;
}
} // namespace

std::string_view store::character_rename(store &data, std::size_t index,
                                         std::string_view name) {
    if (index >= data.characters().size()) {
        return key::errRenameFailed;
    }

    const std::string value = name_trim(name);

    const std::string_view invalid = validate_name(value);

    if (!invalid.empty()) {
        return invalid;
    }

    character &target = data.characters().at(index);
    const std::string old_id = target.id;

    if (old_id == value && target.name == value) {
        return {};
    }

    if (data.character_name_taken(value, old_id)) {
        return key::errNameDuplicateCharacter;
    }

    const character original = target;
    const std::vector<script_document> scripts = data.scripts();
    const bool moved = old_id != value;

    if (moved && !rename_directory(data.character_dir(target),
                                   data.path("characters/" + value))) {
        return key::errRenameFailed;
    }

    return rename_io::commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](character &item, const id_pair &rename) {
            entity_paths::rewrite_character_paths(item, rename);
        },
        [&data](const character &item) { return data.character_save(item); },
        [&data](const id_pair &rename) {
            return rename_io::save_script_renames(data, rename, true);
        },
        [&data, &old_id, &value] {
            rename_directory(data.path("characters/" + value),
                             data.path("characters/" + old_id));
        });
}

std::string_view store::map_rename(store &data, std::size_t index,
                                   std::string_view name) {
    if (index >= data.maps().size()) {
        return key::errRenameFailed;
    }

    const std::string value = name_trim(name);

    const std::string_view invalid = validate_name(value);

    if (!invalid.empty()) {
        return invalid;
    }

    map &target = data.maps().at(index);
    const std::string old_id = target.id;

    if (old_id == value && target.name == value) {
        return {};
    }

    if (data.map_name_taken(value, old_id)) {
        return key::errNameDuplicateMap;
    }

    const map original = target;
    const std::vector<script_document> scripts = data.scripts();
    const bool moved = old_id != value;

    if (moved &&
        !rename_directory(data.map_dir(target), data.path("maps/" + value))) {
        return key::errRenameFailed;
    }

    return rename_io::commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](map &item, const id_pair &rename) {
            entity_paths::rewrite_map_paths(item, rename);
        },
        [&data](const map &item) { return data.map_save(item); },
        [&data](const id_pair &rename) {
            return rename_io::save_script_renames(data, rename, false);
        },
        [&data, &old_id, &value] {
            rename_directory(data.path("maps/" + value),
                             data.path("maps/" + old_id));
        });
}

std::string_view store::script_rename(store &data, std::size_t index,
                                      std::string_view name) {
    if (index >= data.scripts().size()) {
        return key::errRenameFailed;
    }

    const std::string value = name_trim(name);

    const std::string_view invalid = validate_name(value);

    if (!invalid.empty()) {
        return invalid;
    }

    if (!script_name_available(data, value, index)) {
        return key::scriptErrorNameTaken;
    }

    script_document &target = data.scripts().at(index);
    const std::string old_id = target.id;

    if (old_id == value && target.name == value) {
        return {};
    }

    const script_document original = target;
    const std::vector<script_document> scripts;
    const bool moved = old_id != value;

    if (moved && !rename_directory(data.script_dir(target),
                                   data.path("scripts/" + value))) {
        return key::errRenameFailed;
    }

    return rename_io::commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = false},
        [](script_document &item, const id_pair &rename) {
            entity_paths::rewrite_script_voice_paths(item, rename);
        },
        [&data](const script_document &item) {
            // The folder move already carries the snapshot tree to its new
            // name, so only the sidecar documents need their paths repointed.
            std::ignore = script_snapshot_io::script_snapshot_write(data, item);
            return data.script_save(item);
        },
        [](const id_pair &) { return true; },
        [&data, &old_id, &value] {
            rename_directory(data.path("scripts/" + value),
                             data.path("scripts/" + old_id));
        });
}
} // namespace manotete::game::data
