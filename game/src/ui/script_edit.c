#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_actions.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_flow.h"
#include "manotete/game/ui/script_modal.h"
#include "manotete/game/ui/script_work_host.h"

void mano_script_editor_host_draw_script_edit(
    const mano_script_editor_host_t *host) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    if (mano_game_script_view(game) == NULL ||
        mano_script_editor_host_current_script(host) == NULL) {
        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
            mano_theme_backdrop);

        mano_screen_router_set_screen(mano_game_screens(game),
                                      MANO_SCREEN_SCRIPT_LIST);

        return;
    }

    mano_script_state_t *state = mano_game_script_view(game);
    mano_script_state_set_has_synced_script(state, true);

    mano_script_state_set_synced_script_value(
        state, mano_game_script_editor_const(game)->script_index);

    mano_script_work_host_voice_update(mano_game_script_work_ui(game));

    const bool export_busy =
        mano_script_state_video_export(state)->job != NULL ||
        mano_script_state_video_export(state)->cancelling;

    const bool modal_open =
        mano_script_state_message_modal(state)->target > 0.0F ||
        mano_script_state_delete_modal(state)->target > 0.0F ||
        mano_script_export_settings_open(game) || export_busy;

    const bool masked =
        mano_preview_black_blocking(mano_script_state_black(state));

    if (mano_focus_state_interactive(mano_frame_focus(frame)) && !masked &&
        mano_screen_consume_escape(frame)) {
        if (modal_open) {
            mano_script_edit_actions_close_modal(game);
        } else if (mano_focus_state_focus_id(mano_frame_focus(frame)) != 0) {
            mano_focus_state_set_focus_id(mano_frame_focus(frame), 0);
            mano_focus_state_clear_text_focus(mano_frame_focus(frame));
        } else if (!mano_script_edit_close_dropdowns(state, NULL)) {
            (void)mano_script_editor_host_escape(host);
        }
    }

    const bool interactive =
        mano_focus_state_interactive(mano_frame_focus(frame));

    if (modal_open || masked) {
        mano_focus_state_set_interactive(mano_frame_focus(frame), false);
    }

    mano_script_editor_host_draw_script_edit_stage(host);
    mano_script_edit_actions_handle_stage_click(game, frame);
    mano_script_editor_host_draw_script_edit_panels(host);
    mano_focus_state_set_interactive(mano_frame_focus(frame), interactive);

    mano_script_editor_host_draw_script_delete(
        host, frame, mano_script_state_delete_modal(state)->target > 0.0F);

    mano_script_editor_host_draw_script_message(
        host, frame, mano_script_state_message_modal(state)->target > 0.0F);

    mano_script_work_host_draw_settings(mano_game_script_work_ui(game));
    mano_script_editor_host_draw_script_preview_black(host);
}
