#include "manotete/game/ui/script_edit_panels.h"

#include <math.h>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_panel_sync.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_work_host.h"

#define MANO_SCRIPT_EDIT_TOP_HEIGHT 64.0F
#define MANO_SCRIPT_EDIT_BARS_TOP 64.0F
#define MANO_SCRIPT_EDIT_BARS_HEIGHT 112.0F
#define MANO_SCRIPT_EDIT_COLUMNS_TOP 180.0F
#define MANO_SCRIPT_EDIT_COLUMNS_PADDING_X 20.0F
#define MANO_SCRIPT_EDIT_COLUMNS_PADDING_Y 16.0F
#define MANO_SCRIPT_EDIT_CHROME_SPEED 5.0F

mano_rect_t mano_script_edit_editor_top_bar(const mano_frame_t *frame) {
    const mano_rect_t result = {
        0.0F,
        0.0F,
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)),
        MANO_SCRIPT_EDIT_TOP_HEIGHT,
    };

    return result;
}

mano_rect_t mano_script_edit_editor_bars(const mano_frame_t *frame) {
    const mano_rect_t result = {
        0.0F,
        MANO_SCRIPT_EDIT_BARS_TOP,
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)),
        MANO_SCRIPT_EDIT_BARS_HEIGHT,
    };

    return result;
}

mano_rect_t mano_script_edit_editor_stage(const mano_frame_t *frame) {
    // A viewport shorter than the bars leaves the stage nothing to draw into:
    // a negative height would invert every rect derived from it.
    const float height = (float)mano_frame_metrics_dp_height(
                             mano_frame_metrics_of_const(frame)) -
                         MANO_SCRIPT_EDIT_BARS_TOP -
                         MANO_SCRIPT_EDIT_BARS_HEIGHT;

    const mano_rect_t result = {
        0.0F,
        MANO_SCRIPT_EDIT_BARS_TOP + MANO_SCRIPT_EDIT_BARS_HEIGHT,
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)),
        height > 0.0F ? height : 0.0F,
    };

    return result;
}

mano_rect_t mano_script_edit_editor_left_column(const mano_frame_t *frame) {
    const float content_width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)) -
        (MANO_SCRIPT_EDIT_COLUMNS_PADDING_X * 2.0F);

    const float width = content_width > 0.0F ? content_width : 0.0F;

    const float height = (float)mano_frame_metrics_dp_height(
                             mano_frame_metrics_of_const(frame)) -
                         MANO_SCRIPT_EDIT_COLUMNS_TOP -
                         (MANO_SCRIPT_EDIT_COLUMNS_PADDING_Y * 2.0F);

    const mano_rect_t result = {
        MANO_SCRIPT_EDIT_COLUMNS_PADDING_X,
        MANO_SCRIPT_EDIT_COLUMNS_TOP + MANO_SCRIPT_EDIT_COLUMNS_PADDING_Y,
        width * 0.30F,
        height > 0.0F ? height : 0.0F,
    };

    return result;
}

mano_rect_t mano_script_edit_editor_right_column(const mano_frame_t *frame) {
    const float content_width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)) -
        (MANO_SCRIPT_EDIT_COLUMNS_PADDING_X * 2.0F);

    const float width = (content_width > 0.0F ? content_width : 0.0F) * 0.26F;

    const float height = (float)mano_frame_metrics_dp_height(
                             mano_frame_metrics_of_const(frame)) -
                         MANO_SCRIPT_EDIT_COLUMNS_TOP -
                         (MANO_SCRIPT_EDIT_COLUMNS_PADDING_Y * 2.0F);

    const mano_rect_t result = {
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame)) -
            MANO_SCRIPT_EDIT_COLUMNS_PADDING_X - width,
        MANO_SCRIPT_EDIT_COLUMNS_TOP + MANO_SCRIPT_EDIT_COLUMNS_PADDING_Y,
        width,
        height > 0.0F ? height : 0.0F,
    };

    return result;
}

bool mano_script_edit_close_dropdowns(const mano_script_state_t *state,
                                      const bool *keep) {
    bool closed = false;

#define MANO_CLOSE_DROPDOWN(field)                                             \
    do {                                                                       \
        bool *flag = &state->field;                                            \
        if (flag != keep && *flag) {                                           \
            *flag = false;                                                     \
            closed = true;                                                     \
        }                                                                      \
    } while (0)

    MANO_CLOSE_DROPDOWN(music_open);

    MANO_CLOSE_DROPDOWN(tone_open);
    MANO_CLOSE_DROPDOWN(scene_open);
    MANO_CLOSE_DROPDOWN(speaker_open);

    for (size_t row = 0; row < MANO_SCRIPT_EDIT_ACTOR_ROWS; ++row) {
        for (size_t field = 0; field < MANO_SCRIPT_EDIT_ACTOR_FIELDS; ++field) {
            if (mano_script_state_actor_open(state, row, field)) {
                mano_script_state_set_actor_open(state, row, field, false);
                closed = true;
            }
        }
    }

#undef MANO_CLOSE_DROPDOWN

    if (keep == NULL) {
        const mano_rect_t empty = {0.0F, 0.0F, 0.0F, 0.0F};
        mano_script_state_set_dropdown_area(state, empty);
    }

    return closed;
}

void mano_script_edit_reset_column_scroll(const mano_script_state_t *state,
                                          const mano_frame_t *frame) {
    (void)state;
    mano_scroll_widget_t *scrolling = mano_frame_scrolling(frame);

    mano_scroll_widget_reset(
        scrolling,
        mano_widget_key(MANO_SCRIPT_EDIT_LEFT_SCROLL_NAME,
                        sizeof(MANO_SCRIPT_EDIT_LEFT_SCROLL_NAME) - 1U));

    mano_scroll_widget_reset(
        scrolling,
        mano_widget_key(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME,
                        sizeof(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME) - 1U));
}

void mano_script_edit_draw_panels(const mano_game_t *game,
                                  const mano_script_state_t *state,
                                  const mano_frame_t *frame) {
    const mano_rect_t block_area = mano_script_state_dropdown_area(state);
    const mano_rect_t empty = {0.0F, 0.0F, 0.0F, 0.0F};
    mano_script_state_set_dropdown_area(state, empty);

    if (mano_script_editor_host_current_script(mano_game_script_ui(game)) ==
        NULL) {
        return;
    }

    mano_script_edit_panel_sync_line_text(
        state,
        mano_script_editor_host_selected_line(mano_game_script_ui(game)));

    if (mano_script_state_saved_hold(state) > 0.0F) {
        mano_script_state_set_saved_hold(
            state, mano_script_state_saved_hold(state) -
                       mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
    }

    mano_fade_t *saved = mano_script_state_saved(state);
    mano_fade_sync(saved, mano_script_state_saved_hold(state) > 0.0F);
    mano_screen_advance_fade(frame, saved);

    const bool modal_open =
        mano_script_state_message_modal(state)->target > 0.0F ||
        mano_script_state_delete_modal(state)->target > 0.0F;

    const mano_rect_t left_column = mano_script_edit_editor_left_column(frame);

    const mano_rect_t right_column =
        mano_script_edit_editor_right_column(frame);

    // The strip between the operation bars and the columns counts as chrome:
    // crossing it must not hide the panels the pointer is heading toward.
    const mano_rect_t chrome_bridge = {
        0.0F,
        0.0F,
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame)),
        left_column.y,
    };

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const bool over = mano_rect_contains_point(chrome_bridge, mouse) ||
                      mano_rect_contains_point(left_column, mouse) ||
                      mano_rect_contains_point(right_column, mouse);

    const bool moved = mouse.x != mano_script_state_chrome_mouse_x(state) ||
                       mouse.y != mano_script_state_chrome_mouse_y(state);

    mano_script_state_set_chrome_mouse_x(state, mouse.x);
    mano_script_state_set_chrome_mouse_y(state, mouse.y);

    if (!mano_script_state_preview_active(state) &&
        (moved || buttons.pressed)) {
        mano_script_state_set_chrome_visible(state, over);
    }

    mano_fade_t *chrome = mano_script_state_chrome(state);

    mano_fade_sync(chrome, mano_script_state_chrome_visible(state) &&
                               !modal_open &&
                               !mano_script_state_preview_active(state));

    chrome->speed = MANO_SCRIPT_EDIT_CHROME_SPEED;
    mano_screen_advance_fade(frame, chrome);

    if (mano_script_state_chrome_was_visible(state) &&
        !mano_script_state_chrome_visible(state)) {
        mano_script_edit_close_dropdowns(state, NULL);
    }

    mano_script_state_set_chrome_was_visible(
        state, mano_script_state_chrome_visible(state));

    const float alpha = chrome->current;

    if (alpha > 0.0F) {
        // The chrome stops taking input while it is still fading or covered by
        // a dropdown's option panel.
        const bool blocked = mano_script_state_preview_active(state) ||
                             alpha < 1.0F ||
                             mano_rect_contains_point(block_area, mouse);

        mano_input_block_t *guard =
            blocked ? mano_input_block_create(frame) : NULL;

        mano_script_editor_host_draw_top_bar(mano_game_script_ui(game), frame,
                                             state, alpha);

        mano_script_editor_host_draw_bars(mano_game_script_ui(game), frame,
                                          state, alpha);

        mano_script_editor_host_draw_left_column(mano_game_script_ui(game),
                                                 frame, state, alpha);

        mano_script_work_host_draw_right_column(mano_game_script_work_ui(game),
                                                frame, state, alpha);

        mano_input_block_destroy(guard);
    }
}
