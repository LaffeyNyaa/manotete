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
bool save_script_renames(store &data, const id_pair &rename, bool characters) {
    const std::vector<id_pair> renames{rename};
    bool saved = true;

    for (script_document &script : data.scripts()) {
        bool changed = false;

        if (characters) {
            if (script_snapshot_has_character(script, rename.first)) {
                // The folder moves first: a failed move leaves the entry and
                // its files under the old id instead of a half-moved pair.
                if (!script_snapshot_rename_character_folder(data, script.id,
                                                             rename)) {
                    saved = false;
                    continue;
                }

                script_snapshot_rename_character(script, rename);
                changed = true;
            }

            changed = rewrite_script_references(script, renames, {}) || changed;
        } else {
            script_snapshot_rename_map(script, rename);
            changed = rewrite_script_references(script, {}, renames) || changed;
        }

        if (!changed) {
            continue;
        }

        // The sidecar documents follow the rewritten entries; the const save
        // below covers only script.json, so a rename never re-merges the
        // library into the snapshot.
        std::ignore = script_snapshot_write(data, script);

        const script_document &stored = script;
        saved = data.script_save(stored) && saved;
    }

    return saved;
}

/// Puts every script back to its pre-rename snapshot and writes it to disk.
void restore_scripts(store &data, const std::vector<script_document> &scripts) {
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
template <typename entity, typename RewritePaths, typename SaveEntity,
          typename CascadeScripts, typename MoveDirectoryBack>
std::string_view
commit_rename(store &data, entity &target, const entity &original,
              const std::vector<script_document> &scripts,
              const rename_ids &ids, RewritePaths rewrite_paths,
              SaveEntity save_entity, CascadeScripts cascade_scripts,
              MoveDirectoryBack move_back) {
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
        restore_scripts(data, scripts);
    }

    return key::errRenameFailed;
}
} // namespace

std::string_view character_rename(store &data, std::size_t index,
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

    return commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](character &item, const id_pair &rename) {
            rewrite_character_paths(item, rename);
        },
        [&data](const character &item) { return data.character_save(item); },
        [&data](const id_pair &rename) {
            return save_script_renames(data, rename, true);
        },
        [&data, &old_id, &value] {
            rename_directory(data.path("characters/" + value),
                             data.path("characters/" + old_id));
        });
}

std::string_view map_rename(store &data, std::size_t index,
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

    return commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](map &item, const id_pair &rename) {
            rewrite_map_paths(item, rename);
        },
        [&data](const map &item) { return data.map_save(item); },
        [&data](const id_pair &rename) {
            return save_script_renames(data, rename, false);
        },
        [&data, &old_id, &value] {
            rename_directory(data.path("maps/" + value),
                             data.path("maps/" + old_id));
        });
}

std::string_view script_rename(store &data, std::size_t index,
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

    return commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = false},
        [](script_document &item, const id_pair &rename) {
            rewrite_script_voice_paths(item, rename);
        },
        [&data](const script_document &item) {
            // The folder move already carries the snapshot tree to its new
            // name, so only the sidecar documents need their paths repointed.
            std::ignore = script_snapshot_write(data, item);
            return data.script_save(item);
        },
        [](const id_pair &) { return true; },
        [&data, &old_id, &value] {
            rename_directory(data.path("scripts/" + value),
                             data.path("scripts/" + old_id));
        });
}
} // namespace manotete::game::data
