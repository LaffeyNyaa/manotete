#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {

namespace {

using namespace script_edit;

void handle_stage_click(core::state &game, frame_state &frame) {
    script_state &state = *game.script_view;

    if (!state.preview_active || state.black.blocking() ||
        state.stage_fade.phase != stage_fade_phase::None) {
        return;
    }

    if (editor_stage(frame).contains(frame.mouse) && frame.mouse_released &&
        frame.pressed_id == 0) {
        if (!state.preview_typer.complete()) {
            state.preview_typer.finish();
        } else {
            advance_script_preview(game);
        }
    }
}

void close_modal(core::state &game) {
    script_state &state = *game.script_view;

    if (state.video_export.resolution_open ||
        state.video_export.frame_rate_open) {
        state.video_export.resolution_open = false;
        state.video_export.frame_rate_open = false;

        return;
    }

    if (script_export::settings_open(game)) {
        script_export::close_settings(game);

        return;
    }

    if (online_api_dialog::is_open(state.online_api)) {
        online_api_dialog::close(state.online_api);

        return;
    }

    close_script_dialogs(state);
}

} // namespace

void draw_script_edit(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.script_view == nullptr || current_script(game) == nullptr) {
        frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);
        core::set_screen(game, core::screen::ScriptList);

        return;
    }

    script_state &state = *game.script_view;

    state.synced_script = game.script_editor.script_index;

    script_voice::update(game);

    const bool export_busy =
        state.video_export.job != nullptr || state.video_export.cancelling;

    const bool modal_open =
        state.message_modal.target > 0.0f || state.delete_modal.target > 0.0f ||
        script_export::settings_open(game) ||
        online_api_dialog::is_open(state.online_api) || export_busy;

    const bool masked = state.black.blocking();

    if (frame.interactive && !masked && consume_escape(frame)) {
        if (modal_open) {
            close_modal(game);
        } else if (frame.focus_id != 0) {
            frame.focus_id = 0;
            frame.text_focus_id = 0;
        } else if (!close_dropdowns(state, nullptr)) {
            script_flow::escape(game);
        }
    }

    const bool interactive = frame.interactive;

    if (modal_open || masked) {
        frame.interactive = false;
    }

    draw_script_edit_stage(game);
    handle_stage_click(game, frame);

    draw_script_edit_panels(game);

    frame.interactive = interactive;

    draw_script_delete(game, frame, state.delete_modal.target > 0.0f);
    draw_script_message(game, frame, state.message_modal.target > 0.0f);

    script_export::draw_settings(game);

    online_api_dialog::draw(game, state.online_api,
                            online_api_dialog::script_editor_voices_screen);

    draw_script_preview_black(game);
}

} // namespace manotete::game::ui
