#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_bots_layout.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_BOTS_ADD_WIDTH 520.0F
#define MANO_PLAY_BOTS_ADD_HEIGHT 456.0F
#define MANO_PLAY_BOTS_DOT_SIZE 12.0F
#define MANO_PLAY_BOTS_LIST_DENIAL_GAP 12.0F

static const char *play_bot_denial_label(mano_bot_add_reason_t reason) {
    switch (reason) {
    case MANO_BOT_ADD_REASON_NOTENABLED:
        return mano_play_tr("botsDeniedNotEnabled");
    case MANO_BOT_ADD_REASON_NOCONFIG:
        return mano_play_tr("botsDeniedNoConfig");
    case MANO_BOT_ADD_REASON_CAPACITY:
        return mano_play_tr("botsDeniedCapacity");
    case MANO_BOT_ADD_REASON_CHARACTERUNAVAILABLE:
        return mano_play_tr("botsDeniedUnavailable");
    case MANO_BOT_ADD_REASON_NOTADMIN:
        return mano_play_tr("botsDeniedNotAdmin");
    case MANO_BOT_ADD_REASON_NONE:
    default:
        return "";
    }
}

void mano_play_view_handle_add_result(mano_play_view_t *view,
                                      const mano_game_t *game) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        return;
    }

    mano_session_context_t *context = mano_session_context(session);

    if (context == NULL || !context->bot_result_seen) {
        return;
    }

    context->bot_result_seen = false;

    if ((mano_bot_add_reason_t)context->bot_result ==
        MANO_BOT_ADD_REASON_NONE) {
        state->bots_view.denial = MANO_BOT_ADD_REASON_NONE;
        state->bots_view.add_pending = false;
        state->bots_add_open = false;
        return;
    }

    state->bots_view.denial = (mano_bot_add_reason_t)context->bot_result;
    state->bots_view.add_pending = false;
}

void mano_play_view_draw_role_rows(mano_play_view_t *view,
                                   const mano_frame_t *frame,
                                   const mano_playable_role_list_t *roles,
                                   const mano_play_room_driver_t *driver,
                                   mano_rect_t list_box, bool ready,
                                   float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_pane_face(frame, list_box, opacity);

    const mano_rect_t inner = mano_rect_inset(
        list_box,
        (mano_edge_insets_t){MANO_BOTS_LIST_PADDING, MANO_BOTS_LIST_PADDING,
                             MANO_BOTS_LIST_PADDING, MANO_BOTS_LIST_PADDING});

    const float stride = (float)MANO_ROW_HEIGHT + MANO_BOTS_ROW_GAP;
    const float list_content = stride * (float)roles->count;
    const float row_width = mano_scroll_content_width(inner, list_content);

    const mano_widget_id_t list_scroll = mano_widget_key(
        "play-bots-add-scroll", sizeof("play-bots-add-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (size_t index = 0U; index < roles->count; ++index) {
        const mano_playable_role_t *role = &roles->items[index];

        const mano_rect_t row_box = {
            inner.x,
            y,
            row_width,
            (float)MANO_ROW_HEIGHT,
        };

        const mano_widget_id_t row_id = mano_widget_key_index(
            "play-bots-add-row", sizeof("play-bots-add-row") - 1U, index);

        const bool choosable = ready && driver != NULL &&
                               !state->bots_view.add_pending &&
                               !(role->unique && role->taken);

        const bool pressed = mano_play_row_face(frame, row_id, row_box,
                                                choosable, false, opacity);

        if (pressed && choosable) {
            state->bots_view.denial = MANO_BOT_ADD_REASON_NONE;
            state->bots_view.add_pending = true;

            mano_play_room_driver_submit_bot_add(
                driver, (uint32_t)strtoul(role->id, NULL, 10));
        }

        const mano_rect_t dot = {
            row_box.x + MANO_BOTS_TEXT_PADDING,
            row_box.y +
                ((float)MANO_ROW_HEIGHT - MANO_PLAY_BOTS_DOT_SIZE) * 0.5F,
            MANO_PLAY_BOTS_DOT_SIZE,
            MANO_PLAY_BOTS_DOT_SIZE,
        };

        const mano_color_t dot_color = {
            role->color[0],
            role->color[1],
            role->color[2],
            255U,
        };

        mano_draw_list_fill_rounded(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), dot,
            mano_color_scaled_alpha(dot_color, opacity),
            mano_uniform_corners(MANO_THEME_CONTROL_RADIUS));

        mano_text_style_t name_style = mano_make_text_style(
            (int)MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(choosable ? mano_theme_body_text
                                              : mano_theme_secondary,
                                    opacity),
            MANO_TEXT_ALIGN_LEFT, (float)MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        name_style.ellipsis = true;

        const float text_left = mano_rect_right(dot) + MANO_BOTS_PANE_GAP;

        const float text_width =
            mano_rect_right(row_box) - MANO_BOTS_TEXT_PADDING - text_left;

        const mano_rect_t text_box = {
            text_left,
            row_box.y,
            text_width,
            row_box.h,
        };

        const char *name = role->name != NULL ? role->name : "";

        mano_text_engine_draw(
            (mano_text_engine_t *)mano_surface_painter_text(
                mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), name,
            strlen(name), text_box, &name_style);

        y += stride;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), list_scroll, inner,
                                (mano_scroll_view_t){
                                    .content_height = list_content,
                                    .offset = offset,
                                },
                                opacity);
}

void mano_play_view_draw_add_footer(mano_play_view_t *view,
                                    const mano_frame_t *frame,
                                    mano_rect_t footer, float opacity,
                                    bool ready) {
    const char *close_label = mano_play_tr("commonClose");

    const float close_width =
        mano_play_button_width(frame, close_label, strlen(close_label));

    const mano_rect_t close_box = {
        footer.x,
        footer.y,
        close_width,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const mano_button_style_t style = {
        .alpha = opacity,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-bots-add-close",
                            sizeof("play-bots-add-close") - 1U),
            close_box, close_label, strlen(close_label), &style) &&
        ready) {
        mano_play_view_state(view)->bots_add_open = false;
    }
}

void mano_play_view_draw_bots_add_window(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame, bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float opacity = mano_fade_alpha(&state->bots_add);
    const bool ready = open && mano_fade_revealed(&state->bots_add);
    const char *title = mano_play_tr("botsAddTitle");

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame,
                                  (mano_dialog_shape_t){
                                      .width = MANO_PLAY_BOTS_ADD_WIDTH,
                                      .height = MANO_PLAY_BOTS_ADD_HEIGHT,
                                      .margin = MANO_PLAY_MODAL_MARGIN,
                                  },
                                  title, strlen(title), opacity, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);
    mano_play_view_handle_add_result(view, game);

    mano_playable_role_list_t roles = mano_playable_roles(game);
    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);

    const mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(active);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);
    const float body_top = area.y + MANO_BOTS_WINDOW_TOP_GAP;

    const mano_rect_t body = {
        area.x,
        body_top,
        area.w,
        footer.y - MANO_BOTS_FOOTER_GAP - body_top,
    };

    const char *denial = play_bot_denial_label(state->bots_view.denial);
    const size_t denial_size = strlen(denial);
    float denial_height = 0.0F;
    mano_text_style_t denial_style = {0};

    if (denial_size > 0U) {
        denial_style = mano_make_text_style(
            (int)MANO_THEME_SMALL_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

        denial_style.wrap = true;

        denial_height = mano_text_engine_measure_height(
            (mano_text_engine_t *)mano_surface_painter_text(
                mano_frame_surfaces(frame)),
            denial, denial_size, &denial_style, body.w);
    }

    const float denial_block =
        denial_size > 0U ? denial_height + MANO_PLAY_BOTS_LIST_DENIAL_GAP
                         : 0.0F;

    const mano_rect_t list_box = {
        body.x,
        body.y,
        body.w,
        body.h - denial_block,
    };

    mano_play_view_draw_role_rows(view, frame, &roles, driver, list_box, ready,
                                  opacity);

    if (denial_size > 0U) {
        const mano_rect_t denial_box = {
            body.x,
            mano_rect_bottom(list_box) + MANO_PLAY_BOTS_LIST_DENIAL_GAP,
            body.w,
            denial_height,
        };

        mano_text_engine_draw(
            (mano_text_engine_t *)mano_surface_painter_text(
                mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), denial,
            denial_size, denial_box, &denial_style);
    }

    mano_play_view_draw_add_footer(view, frame, footer, opacity, ready);
    mano_playable_role_list_destroy(&roles);
    mano_dialog_window_destroy(shell);
}
