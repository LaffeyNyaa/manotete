#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
void ui::editor_host::update_dialogs(frame &frame,
                                     character_state &view) const {
    core::game &game = owner();

    if (view.delete_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open(),
            game.screens_ui().delete_confirm_text());

        if (action == card_dialog_action::Confirm) {
            game.execute_delete();
            game.delete_confirm_open() = false;
            view.expressions = reorder_list_view{};
            view.expressions_ready = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open() = false;
        }
    }

    if (game.packages().active_modal() == core::package_modal::Message) {
        view.package_message_text = game.packages().message();
    }

    if (view.package_message_modal.visible()) {
        const card_dialog_action action = cards_helpers::draw_message_modal(
            frame, view.package_message_modal.current,
            game.packages().active_modal() == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (action != card_dialog_action::None) {
            game.close_package_modal();
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}
} // namespace manotete::game::ui
