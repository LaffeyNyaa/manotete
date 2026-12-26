#include <cstddef>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/card_dialog_drawer.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
card_dialog_action cards_helpers::draw_delete_modal(frame &frame, float opacity,
                                                    bool interactive,
                                                    std::string_view text) {
    return detail::card_dialog_drawer::draw_dialog(
        frame, opacity, interactive,
        {
            .title = engine::i18n::tr(engine::i18n::key::dialogDeleteTitle),
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonDelete),
            .danger = true,
        },
        true);
}

card_dialog_action cards_helpers::draw_package_modal(
    frame &frame, float opacity, bool interactive, std::string_view title,
    std::string_view text, std::string_view confirm, bool cancel, bool danger) {
    return detail::card_dialog_drawer::draw_dialog(
        frame, opacity, interactive,
        {.title = title, .text = text, .confirm = confirm, .danger = danger},
        cancel);
}

card_dialog_action cards_helpers::draw_message_modal(frame &frame,
                                                     float opacity,
                                                     bool interactive,
                                                     std::string_view title,
                                                     std::string_view text) {
    return detail::card_dialog_drawer::draw_dialog(
        frame, opacity, interactive,
        {
            .title = title,
            .text = text,
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
        },
        false);
}

std::string ui::screen_host::delete_confirm_text() const {
    core::game &game = owner();
    std::string_view name;
    std::string_view key;

    switch (game.delete_type()) {
    case core::delete_kind::Character:
        if (game.delete_index() < game.data()->characters().size()) {
            name = game.data()->characters().at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteCharacter;
        }

        break;
    case core::delete_kind::Map:
        if (game.delete_index() < game.data()->maps().size()) {
            name = game.data()->maps().at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteMap;
        }

        break;

    case core::delete_kind::Expression: {
        const data::character *entry = game.current_character();

        if (entry != nullptr &&
            game.delete_index() < entry->expressions.size()) {
            name = entry->expressions.at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteExpression;
        }

        break;
    }

    case core::delete_kind::Scene: {
        const data::map *entry = game.current_map();

        if (entry != nullptr && game.delete_index() < entry->scenes.size()) {
            name = entry->scenes.at(game.delete_index()).name;
            key = engine::i18n::key::dialogDeleteScene;
        }

        break;
    }
    case core::delete_kind::None:
        break;
    }

    if (name.empty() || key.empty()) {
        return {};
    }

    return engine::i18n::format(key, name);
}
} // namespace manotete::game::ui
