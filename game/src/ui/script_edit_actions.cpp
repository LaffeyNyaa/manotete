#include "manotete/game/ui/script_edit_actions.h"

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::frame;
} // namespace

void script_edit_actions::handle_stage_click(core::game &game, frame &frame) {
    script_state &state = *game.script_view();

    if (!state.preview_active || state.black.blocking() ||
        state.stage_fade.phase != stage_fade_phase::None) {
        return;
    }

    if (script_edit::editor_stage(frame).contains(frame.pointer().mouse()) &&
        frame.pointer().buttons().released && frame.focus().pressed_id() == 0) {
        if (!state.preview_typer.complete()) {
            state.preview_typer.finish();
        } else {
            game.script_ui().advance_script_preview();
        }
    }
}

void script_edit_actions::close_modal(core::game &game) {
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
} // namespace manotete::game::ui::detail
