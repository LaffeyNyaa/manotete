#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_edit_actions.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::script_edit_actions;
} // namespace

void ui::script_editor_host::draw_script_edit() const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();

    if (game.script_view() == nullptr ||
        game.script_ui().current_script() == nullptr) {
        frame.surfaces().draw().fill(frame.metrics().viewport(),
                                     engine::ui::theme::backdrop);

        game.screens().set_screen(core::screen::ScriptList);
        return;
    }

    script_state &state = *game.script_view();

    state.synced_script = game.script_editor().script_index;

    game.script_work_ui().script_voice_update();

    const bool export_busy =
        state.video_export.job != nullptr || state.video_export.cancelling;

    const bool modal_open =
        state.message_modal.target > 0.0F || state.delete_modal.target > 0.0F ||
        script_export::settings_open(game) ||
        online_api_dialog::is_open(state.online_api) || export_busy;

    const bool masked = state.black.blocking();

    if (frame.focus().interactive() && !masked &&
        screen_helpers::consume_escape(frame)) {
        if (modal_open) {
            script_edit_actions::close_modal(game);
        } else if (frame.focus().focus_id() != 0) {
            frame.focus().set_focus_id(0);
            frame.focus().clear_text_focus();
        } else if (!script_edit::script_edit_panels_helpers::close_dropdowns(
                       state, nullptr)) {
            (void)game.script_ui().escape();
        }
    }

    const bool interactive = frame.focus().interactive();

    if (modal_open || masked) {
        frame.focus().set_interactive(false);
    }

    game.script_ui().draw_script_edit_stage();
    script_edit_actions::handle_stage_click(game, frame);

    game.script_ui().draw_script_edit_panels();

    frame.focus().set_interactive(interactive);

    game.script_ui().draw_script_delete(frame,
                                        state.delete_modal.target > 0.0F);

    game.script_ui().draw_script_message(frame,
                                         state.message_modal.target > 0.0F);

    game.script_work_ui().draw_settings();

    game.lobby_ui().draw(state.online_api,
                         online_api_dialog::script_editor_voices_screen);

    game.script_ui().draw_script_preview_black();
}
} // namespace manotete::game::ui
