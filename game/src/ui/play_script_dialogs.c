#include <string.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_script_panel.h"
#include "manotete/game/ui/play_script_panel_gate.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/script_add_dialog.h"

#define MANO_PLAY_SCRIPT_WINDOW_MARGIN 24.0F
#define MANO_PLAY_SCRIPT_ADD_WIDTH 480.0F
#define MANO_PLAY_SCRIPT_ADD_HEIGHT 188.0F
#define MANO_PLAY_SCRIPT_DELETE_WIDTH 480.0F
#define MANO_PLAY_SCRIPT_DELETE_HEIGHT 200.0F

static void play_draw_script_add_modal(mano_play_view_t *view,
                                       mano_game_t *game, mano_frame_t *frame,
                                       bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float opacity = mano_fade_alpha(&state->script_panel.add);

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    const mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(active);

    if (driver == NULL || !mano_play_room_driver_script_available(driver)) {
        return;
    }

    const bool ready =
        mano_play_script_panel_gate_ready(&state->script_panel.add, open);

    const char *title = mano_play_tr("playScriptAddTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = MANO_PLAY_SCRIPT_ADD_WIDTH,
                                      .height = MANO_PLAY_SCRIPT_ADD_HEIGHT,
                                      .margin = MANO_PLAY_SCRIPT_WINDOW_MARGIN,
                                  },
                                  title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);
    mano_session_t *session = mano_game_session(game);
    mano_script_add_dialog_refresh_library_options(state, session);

    const mano_rect_t dropdown_row = {
        area.x,
        area.y,
        area.w,
        (float)MANO_ROW_HEIGHT,
    };

    mano_script_add_dialog_draw_library_row(frame, state, dropdown_row, ready,
                                            opacity);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const bool addable = state->script_panel.add_choice.size != 0U &&
                         state->script_panel.library_options.count > 0U;

    const char *confirm = mano_play_tr("commonConfirm");
    const char *cancel = mano_play_tr("commonCancel");

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer,
        (mano_dialog_labels_t){
            .confirm = confirm,
            .confirm_size = strlen(confirm),
            .cancel = cancel,
            .cancel_size = strlen(cancel),
        },
        (mano_dialog_look_t){
            .confirm_primary = true,
            .confirm_danger = false,
            .confirm_enabled = addable,
            .opacity = opacity,
        },
        mano_widget_key("play-script-add-confirm",
                        sizeof("play-script-add-confirm") - 1U),
        mano_widget_key("play-script-add-cancel",
                        sizeof("play-script-add-cancel") - 1U));

    mano_script_add_dialog_apply_add_result(frame, state, session, action,
                                            ready, addable);

    mano_dialog_window_destroy(shell);
}

static void play_draw_script_delete_modal(mano_play_view_t *view,
                                          mano_game_t *game,
                                          mano_frame_t *frame, bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float opacity = mano_fade_alpha(&state->script_panel.remove);

    if (opacity <= 0.0F) {
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    const mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(active);

    if (driver == NULL || !mano_play_room_driver_script_available(driver)) {
        return;
    }

    const bool ready =
        mano_play_script_panel_gate_ready(&state->script_panel.remove, open);

    const char *title = mano_play_tr("playScriptDeleteTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = MANO_PLAY_SCRIPT_DELETE_WIDTH,
                                      .height = MANO_PLAY_SCRIPT_DELETE_HEIGHT,
                                      .margin = MANO_PLAY_SCRIPT_WINDOW_MARGIN,
                                  },
                                  title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);

    mano_text_style_t question_style = mano_make_text_style(
        (int)MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    question_style.wrap = true;

    const char *question = mano_play_tr("playScriptDeleteConfirm");

    const float question_height = mano_text_engine_measure_height(
        (mano_text_engine_t *)mano_surface_painter_text(
            mano_frame_surfaces(frame)),
        question, strlen(question), &question_style, area.w);

    const mano_rect_t question_box = {
        area.x,
        area.y,
        area.w,
        question_height,
    };

    mano_text_engine_draw((mano_text_engine_t *)mano_surface_painter_text(
                              mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          question, strlen(question), question_box,
                          &question_style);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);
    const bool removable = state->script_panel.selected.size != 0U;
    const char *confirm = mano_play_tr("commonDelete");
    const char *cancel = mano_play_tr("commonCancel");

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer,
        (mano_dialog_labels_t){
            .confirm = confirm,
            .confirm_size = strlen(confirm),
            .cancel = cancel,
            .cancel_size = strlen(cancel),
        },
        (mano_dialog_look_t){
            .confirm_primary = false,
            .confirm_danger = false,
            .confirm_enabled = removable,
            .opacity = opacity,
        },
        mano_widget_key("play-script-delete-confirm",
                        sizeof("play-script-delete-confirm") - 1U),
        mano_widget_key("play-script-delete-cancel",
                        sizeof("play-script-delete-cancel") - 1U));

    const bool cancelled =
        mano_form_dialog_cancelled(frame, action == MANO_DIALOG_ACTION_CANCEL);

    if (cancelled) {
        state->script_panel.remove_open = false;
    } else if (action == MANO_DIALOG_ACTION_CONFIRM && ready && removable) {
        mano_play_room_driver_submit_script_remove(
            driver, mano_play_text_cstr(&state->script_panel.selected),
            state->script_panel.selected.size);

        mano_play_text_clear(&state->script_panel.selected);
        state->script_panel.remove_open = false;
        state->script_panel.refresh_delay = 0.0F;
    }

    mano_dialog_window_destroy(shell);
}

void mano_play_view_draw_script_add_modal(mano_play_view_t *view,
                                          const mano_game_t *game,
                                          const mano_frame_t *frame,
                                          bool open) {
    play_draw_script_add_modal(view, game, frame, open);
}

void mano_play_view_draw_script_delete_modal(mano_play_view_t *view,
                                             const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             bool open) {
    play_draw_script_delete_modal(view, game, frame, open);
}
