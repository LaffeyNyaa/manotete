#include "manotete/game/ui/script_edit_actions.h"

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_work_host.h"

void mano_script_edit_actions_handle_stage_click(const mano_game_t *game,
                                                 const mano_frame_t *frame) {
    mano_script_state_t *state = mano_game_script_view(game);

    if (!mano_script_state_preview_active(state) ||
        mano_preview_black_blocking(mano_script_state_black(state)) ||
        mano_script_state_stage_fade(state)->phase !=
            MANO_STAGE_FADE_PHASE_NONE) {
        return;
    }

    const mano_rect_t stage = mano_script_edit_editor_stage(frame);

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    if (mano_rect_contains_point(stage, mouse) && buttons.released &&
        mano_focus_state_pressed_id(mano_frame_focus(frame)) == 0U) {
        mano_typewriter_t *typer = mano_script_state_preview_typer(state);

        if (!mano_typewriter_complete(typer)) {
            mano_typewriter_finish(typer);
        } else {
            mano_script_editor_host_advance_preview(mano_game_script_ui(game));
        }
    }
}

void mano_script_edit_actions_close_modal(const mano_game_t *game) {
    mano_script_state_t *state = mano_game_script_view(game);

    mano_online_api_state_t *online = mano_script_state_online_api(state);

    if (mano_online_api_is_open(online)) {
        mano_online_api_close(online);
        return;
    }

    if (mano_script_state_resolution_open(state) ||
        mano_script_state_frame_rate_open(state)) {
        mano_script_state_set_resolution_open(state, false);
        mano_script_state_set_frame_rate_open(state, false);
        return;
    }

    if (mano_script_export_settings_open(game)) {
        mano_script_work_host_close_settings(mano_game_script_work_ui(game));
        return;
    }

    mano_script_close_dialogs(state);
}
