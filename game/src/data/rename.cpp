#include "manotete/game/data/rename.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/rename_transaction.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"

namespace manotete::game::data {
namespace key = engine::i18n::key;

namespace {
std::string_view validate_name(const std::string &value) {
    if (value.empty()) {
        return key::errNameEmpty;
    }

    if (!name_usable(value)) {
        return key::errNameInvalid;
    }

    return {};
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

    return detail::rename_transaction::commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](character &item, const id_pair &rename) {
            entity_paths::rewrite_character_paths(item, rename);
        },
        [&data](const character &item) { return data.character_save(item); },
        [&data](const id_pair &rename) {
            return detail::rename_transaction::save_script_renames(data, rename,
                                                                   true);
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

    return detail::rename_transaction::commit_rename(
        data, target, original, scripts,
        {.old_id = old_id, .new_id = value, .moved = moved, .cascades = true},
        [](map &item, const id_pair &rename) {
            entity_paths::rewrite_map_paths(item, rename);
        },
        [&data](const map &item) { return data.map_save(item); },
        [&data](const id_pair &rename) {
            return detail::rename_transaction::save_script_renames(data, rename,
                                                                   false);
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

    return detail::rename_transaction::commit_rename(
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
