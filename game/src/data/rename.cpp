#include "manotete/game/data/rename.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"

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

    if (moved) {
        rewrite_character_paths(target, {old_id, value});
        target.id = value;
    }

    target.name = value;

    bool saved = data.character_save(target);

    if (moved) {
        const std::vector<id_pair> renames{id_pair{old_id, value}};

        for (script_document &script : data.scripts()) {
            if (!rewrite_script_references(script, renames, {})) {
                continue;
            }

            saved = data.script_save(script) && saved;
        }
    }

    if (saved) {
        return {};
    }

    if (moved) {
        rename_directory(data.path("characters/" + value),
                         data.path("characters/" + old_id));
    }

    data.characters().at(index) = original;
    std::ignore = data.character_save(original);

    data.scripts() = scripts;

    for (const script_document &script : data.scripts()) {
        std::ignore = data.script_save(script);
    }

    return key::errRenameFailed;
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

    if (moved) {
        rewrite_map_paths(target, {old_id, value});
        target.id = value;
    }

    target.name = value;

    bool saved = data.map_save(target);

    if (moved) {
        const std::vector<id_pair> renames{id_pair{old_id, value}};

        for (script_document &script : data.scripts()) {
            if (!rewrite_script_references(script, {}, renames)) {
                continue;
            }

            saved = data.script_save(script) && saved;
        }
    }

    if (saved) {
        return {};
    }

    if (moved) {
        rename_directory(data.path("maps/" + value),
                         data.path("maps/" + old_id));
    }

    data.maps().at(index) = original;
    std::ignore = data.map_save(original);

    data.scripts() = scripts;

    for (const script_document &script : data.scripts()) {
        std::ignore = data.script_save(script);
    }

    return key::errRenameFailed;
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
    const bool moved = old_id != value;

    if (moved && !rename_directory(data.script_dir(target),
                                   data.path("scripts/" + value))) {
        return key::errRenameFailed;
    }

    if (moved) {
        rewrite_script_voice_paths(target, {old_id, value});
        target.id = value;
    }

    target.name = value;

    if (data.script_save(target)) {
        return {};
    }

    if (moved) {
        rename_directory(data.path("scripts/" + value),
                         data.path("scripts/" + old_id));
    }

    data.scripts().at(index) = original;
    std::ignore = data.script_save(original);

    return key::errRenameFailed;
}
} // namespace manotete::game::data
