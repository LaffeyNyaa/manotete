#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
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
struct script_edit_local {
    static void handle_stage_click(core::game &game, frame &frame);
    static void close_modal(core::game &game);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using namespace script_edit;

void script_edit_local::handle_stage_click(core::game &game, frame &frame) {
    script_state &state = *game.script_view();

    if (!state.preview_active || state.black.blocking() ||
        state.stage_fade.phase != stage_fade_phase::None) {
        return;
    }

    if (editor_stage(frame).contains(frame.pointer().mouse()) &&
        frame.pointer().buttons().released && frame.focus().pressed_id() == 0) {
        if (!state.preview_typer.complete()) {
            state.preview_typer.finish();
        } else {
            game.script_ui().advance_script_preview();
        }
    }
}

void script_edit_local::close_modal(core::game &game) {
    script_state &state = *game.script_view();

    if (state.video_export.resolution_open ||
        state.video_export.frame_rate_open) {
        state.video_export.resolution_open = false;
        state.video_export.frame_rate_open = false;
        return;
    }

    if (script_export::settings_open(game)) {
        game.script_work_ui().close_settings();
        return;
    }

    if (online_api_dialog::is_open(state.online_api)) {
        online_api_dialog::online_api_dialog_helpers::close(state.online_api);
        return;
    }

    script_modal_helpers::close_script_dialogs(state);
}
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
            script_edit_local::close_modal(game);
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
    script_edit_local::handle_stage_click(game, frame);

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
