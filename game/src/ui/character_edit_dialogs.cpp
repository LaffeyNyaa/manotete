#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_form.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {

void update_dialogs(core::state &game, frame_state &frame,
                    character_state &view) {
    if (view.delete_modal.current > 0.0f) {
        const card_dialog_action action = draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open,
            delete_confirm_text(game));

        if (action == card_dialog_action::Confirm) {
            editor::execute_delete(game);
            game.delete_confirm_open = false;
            view.expressions = reorder_list_view{};
            view.expressions_ready = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open = false;
        }
    }

    if (game.package_modal_active == core::package_modal::Message) {
        view.package_message_text = game.package_message;
    }

    if (view.package_message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, view.package_message_modal.current,
            game.package_modal_active == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (action != card_dialog_action::None) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}

} // namespace manotete::game::ui
