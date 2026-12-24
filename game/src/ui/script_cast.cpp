#include "manotete/game/ui/script_cast.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"

namespace manotete::game::ui::script_cast {
} // namespace manotete::game::ui::script_cast

namespace manotete::game::ui {
std::vector<script_cast::character_choice>
script_editor_host::character_choices() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_cast;
    std::vector<character_choice> choices;

    const auto note = [&choices](const data::character &entry) {
        const bool known = std::ranges::any_of(
            choices, [&entry](const character_choice &choice) {
                return choice.id == entry.id;
            });

        if (!known) {
            choices.push_back({.id = entry.id, .name = entry.name});
        }
    };

    // The snapshot entries lead: the script speaks with the cast it saved
    // before the library's current copy of the same id.
    if (const data::script_document *script = game.script_ui().current_script();
        script != nullptr) {
        for (const data::character &entry : script->snapshot.characters) {
            note(entry);
        }
    }

    for (const data::character &entry : game.data()->characters()) {
        note(entry);
    }

    return choices;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_cast {

} // namespace manotete::game::ui::script_cast

namespace manotete::game::ui {
std::vector<std::string>
script_editor_host::expression_choices(std::string_view character_id) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_cast;
    std::vector<std::string> names;

    const auto note = [&names](const data::expression &item) {
        if (std::ranges::find(names, item.name) == names.end()) {
            names.push_back(item.name);
        }
    };

    if (const data::character *resolved =
            game.script_ui().character_by_id(character_id);
        resolved != nullptr) {
        for (const data::expression &item : resolved->expressions) {
            note(item);
        }
    }

    const auto local =
        std::ranges::find_if(game.data()->characters(),
                             [&character_id](const data::character &entry) {
                                 return entry.id == character_id;
                             });

    if (local != game.data()->characters().end()) {
        for (const data::expression &item : local->expressions) {
            note(item);
        }
    }

    return names;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_cast {
} // namespace manotete::game::ui::script_cast
