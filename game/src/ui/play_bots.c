#include <math.h>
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
#include "manotete/game/net/protocol_bot_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/bots_stats_caption.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/play_bots_layout.h"
#include "manotete/game/ui/play_bots_view.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_BOTS_WINDOW_WIDTH 720.0F
#define MANO_PLAY_BOTS_WINDOW_HEIGHT 520.0F
#define MANO_PLAY_BOTS_LIST_WIDTH 236.0F
#define MANO_PLAY_BOTS_CONVERSATION_WIDTH 220.0F
#define MANO_PLAY_BOTS_SPLIT_WIDTH                                             \
    (MANO_PLAY_BOTS_LIST_WIDTH + MANO_BOTS_PANE_GAP +                          \
     MANO_PLAY_BOTS_CONVERSATION_WIDTH)
#define MANO_PLAY_BOTS_STACKED_LIST_HEIGHT                                     \
    ((4.0F * (MANO_ROW_HEIGHT + MANO_BOTS_ROW_GAP)) - MANO_BOTS_ROW_GAP)
#define MANO_PLAY_BOTS_LIST_ACTIONS_GAP 12.0F
#define MANO_PLAY_BOTS_STATUS_SIZE 14

static const char *play_bot_status_label(uint8_t status) {
    switch ((mano_bot_status_t)status) {
    case MANO_BOT_STATUS_THINKING:
        return mano_play_tr("botsStatusThinking");
    case MANO_BOT_STATUS_JOINED:
        return mano_play_tr("botsStatusJoined");
    case MANO_BOT_STATUS_WAITINGSYNC:
    default:
        return mano_play_tr("botsStatusWaitingSync");
    }
}

static mano_rect_t play_bots_button_box(mano_frame_t *frame, mano_point_t at,
                                        const char *label, float height) {
    return mano_screen_button_box(frame, at, label, strlen(label),
                                  (mano_button_metrics_t){
                                      .size = MANO_THEME_BODY_SIZE,
                                      .padding = 12.0F,
                                      .height = height,
                                  });
}

void mano_play_view_draw_bots_list(mano_play_view_t *view,
                                   const mano_game_t *game,
                                   const mano_frame_t *frame,
                                   mano_rect_t list_box, bool ready,
                                   float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        return;
    }

    const mano_session_context_t *context = mano_session_context(session);

    if (context == NULL) {
        return;
    }

    mano_play_pane_face(frame, list_box, opacity);

    const mano_rect_t inner =
        mano_rect_inset(list_box, (mano_edge_insets_t){
                                      MANO_BOTS_LIST_PADDING,
                                      MANO_BOTS_LIST_PADDING,
                                      MANO_BOTS_LIST_PADDING,
                                      MANO_BOTS_LIST_PADDING,
                                  });

    const float stride = MANO_ROW_HEIGHT + MANO_BOTS_ROW_GAP;
    const float list_content = stride * (float)context->bots.count;
    // The bar's band comes off the rows only while the list scrolls: a room
    // with a few bots keeps every dp of the name for its status label.
    const float row_width = mano_scroll_content_width(inner, list_content);

    const mano_widget_id_t list_scroll = mano_widget_key(
        "play-bots-list-scroll", sizeof("play-bots-list-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), list_scroll, inner, list_content);

    float y = inner.y - offset;

    for (size_t index = 0U; index < context->bots.count; ++index) {
        const mano_bot_info_t *row = &context->bots.items[index];
        const mano_rect_t row_box = {inner.x, y, row_width, MANO_ROW_HEIGHT};

        const mano_widget_id_t row_id = mano_widget_key_index(
            "play-bots-row", sizeof("play-bots-row") - 1U, index);

        if (mano_play_row_face(frame, row_id, row_box, ready,
                               row->player_id == state->bots_view.selected,
                               opacity)) {
            state->bots_view.selected = row->player_id;
        }

        const char *status = play_bot_status_label(row->status);
        const size_t status_size = strlen(status);

        mano_text_style_t status_style = mano_make_text_style(
            MANO_PLAY_BOTS_STATUS_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_RIGHT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        status_style.ellipsis = true;

        const float status_width = mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)), status,
            status_size, &status_style);

        mano_text_style_t name_style = mano_make_text_style(
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_body_text, opacity),
            MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

        name_style.ellipsis = true;

        const float text_left = row_box.x + MANO_BOTS_TEXT_PADDING;
        const float text_width = row_box.w - (MANO_BOTS_TEXT_PADDING * 2.0F);

        const char *name =
            row->character_name != NULL ? row->character_name : "";

        const mano_rect_t name_box = {
            text_left,
            row_box.y,
            fmaxf(1.0F, text_width - status_width - MANO_BOTS_ROW_GAP),
            row_box.h,
        };

        const mano_rect_t status_box = {
            text_left + text_width - status_width,
            row_box.y,
            status_width,
            row_box.h,
        };

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), name,
            strlen(name), name_box, &name_style);

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), status,
            status_size, status_box, &status_style);

        y += stride;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), list_scroll, inner,
                                (mano_scroll_view_t){
                                    .content_height = list_content,
                                    .offset = offset,
                                },
                                opacity);

    if (context->bots.count == 0U) {
        const char *empty = mano_play_tr("botsEmpty");

        mano_play_label(frame, inner, empty, strlen(empty),
                        MANO_THEME_SMALL_SIZE,
                        mano_color_scaled_alpha(mano_theme_secondary, opacity),
                        MANO_TEXT_ALIGN_CENTER);
    }
}

void mano_play_view_draw_bots_buttons(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_rect_t list_box, float buttons_y,
                                      bool ready, float opacity,
                                      const mano_bot_info_t *bot) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        return;
    }

    mano_session_context_t *context = mano_session_context(session);

    if (context == NULL) {
        return;
    }

    const char *add_label = mano_play_tr("commonAdd");

    const mano_rect_t add_box =
        play_bots_button_box(frame, (mano_point_t){list_box.x, buttons_y},
                             add_label, MANO_ROW_HEIGHT);

    const mano_button_style_t add_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-bots-add", sizeof("play-bots-add") - 1U),
            add_box, add_label, strlen(add_label), &add_style) &&
        ready) {
        // A result that arrived while the add window was closed is stale; the
        // new attempt starts from a clean answer.
        context->bot_result_seen = false;
        context->bot_result = MANO_BOT_ADD_REASON_NONE;
        state->bots_view.denial = MANO_BOT_ADD_REASON_NONE;
        state->bots_view.add_pending = false;
        state->bots_add_open = true;
    }

    const char *kick_label = mano_play_tr("botsKick");

    const mano_rect_t kick_box = play_bots_button_box(
        frame,
        (mano_point_t){mano_rect_right(add_box) + MANO_BOTS_ROW_GAP, buttons_y},
        kick_label, MANO_ROW_HEIGHT);

    const mano_button_style_t kick_style = {
        .alpha = opacity,
        .disabled = bot == NULL,
    };

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-bots-kick", sizeof("play-bots-kick") - 1U),
            kick_box, kick_label, strlen(kick_label), &kick_style) &&
        ready && bot != NULL) {
        const mano_play_driver_t *active =
            mano_game_active_play_driver_const(game);

        if (active != NULL) {
            mano_play_driver_submit_kick(active, bot->player_id);
        }
    }
}

void mano_play_view_draw_bots_footer(mano_play_view_t *view,
                                     const mano_frame_t *frame,
                                     const mano_bot_info_t *bot,
                                     mano_rect_t footer, float opacity,
                                     bool ready) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const char *close_label = mano_play_tr("commonClose");

    const mano_rect_t close_box =
        play_bots_button_box(frame, (mano_point_t){footer.x, footer.y},
                             close_label, MANO_THEME_MODAL_FOOTER_HEIGHT);

    const mano_button_style_t close_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-bots-close", sizeof("play-bots-close") - 1U),
            close_box, close_label, strlen(close_label), &close_style) &&
        ready) {
        state->bots_open = false;
    }

    if (bot == NULL) {
        return;
    }

    const mano_text_result_t stats =
        mano_bots_stats_caption_text(bot->context_tokens, bot->cache_permille);

    if (stats.text == NULL) {
        return;
    }

    mano_text_style_t stats_style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_RIGHT, MANO_THEME_MODAL_FOOTER_HEIGHT,
        MANO_FONT_FACE_BODY);

    stats_style.ellipsis = true;

    const mano_rect_t stats_box = {
        mano_rect_right(close_box) + MANO_BOTS_PANE_GAP,
        footer.y,
        fmaxf(0.0F, mano_rect_right(footer) - mano_rect_right(close_box) -
                        MANO_BOTS_PANE_GAP),
        footer.h,
    };

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          stats.text, strlen(stats.text), stats_box,
                          &stats_style);

    free(stats.text);
}

static mano_bots_body_boxes_t play_bots_boxes_for(mano_rect_t body) {
    mano_bots_body_boxes_t boxes = {0};
    const float buttons_row = MANO_ROW_HEIGHT;

    if (body.w >= MANO_PLAY_BOTS_SPLIT_WIDTH) {
        boxes.list = (mano_rect_t){
            body.x,
            body.y,
            MANO_PLAY_BOTS_LIST_WIDTH,
            fmaxf(0.0F, mano_rect_bottom(body) - buttons_row -
                            MANO_PLAY_BOTS_LIST_ACTIONS_GAP - body.y),
        };

        boxes.buttons_y =
            mano_rect_bottom(boxes.list) + MANO_PLAY_BOTS_LIST_ACTIONS_GAP;

        boxes.pane = (mano_rect_t){
            mano_rect_right(boxes.list) + MANO_BOTS_PANE_GAP,
            body.y,
            fmaxf(0.0F, mano_rect_right(body) - mano_rect_right(boxes.list) -
                            MANO_BOTS_PANE_GAP),
            body.h,
        };

        return boxes;
    }

    const float list_height =
        fminf(MANO_PLAY_BOTS_STACKED_LIST_HEIGHT, body.h * 0.45F);

    boxes.list = (mano_rect_t){body.x, body.y, body.w, list_height};

    boxes.buttons_y =
        mano_rect_bottom(boxes.list) + MANO_PLAY_BOTS_LIST_ACTIONS_GAP;

    const float pane_y = boxes.buttons_y + buttons_row + MANO_BOTS_PANE_GAP;

    boxes.pane = (mano_rect_t){
        body.x,
        pane_y,
        body.w,
        fmaxf(0.0F, mano_rect_bottom(body) - pane_y),
    };

    return boxes;
}

void mano_play_view_draw_bots_window(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame, bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const float opacity = mano_fade_alpha(&state->bots);
    const bool ready = open && mano_fade_revealed(&state->bots);

    // The add window draws above this one from the same popup pass, so it
    // covers the roster while it is on screen, even while it fades out;
    // leaving the rows live underneath lets a tap through its dim pick a
    // different bot.
    const bool covered = mano_play_fade_visible(&state->bots_add);
    const char *title = mano_play_tr("botsTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_BOTS_WINDOW_WIDTH,
            .height = MANO_PLAY_BOTS_WINDOW_HEIGHT,
            .margin = MANO_PLAY_MODAL_MARGIN,
        },
        title, strlen(title), opacity, ready && !covered);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t area = mano_dialog_window_content(shell);
    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        mano_dialog_window_destroy(shell);
        return;
    }

    mano_session_context_t *context = mano_session_context(session);

    if (context == NULL) {
        mano_dialog_window_destroy(shell);
        return;
    }

    const mano_play_driver_t *active = mano_game_active_play_driver_const(game);
    mano_play_room_driver_t *driver = mano_play_driver_as_room_driver(active);

    mano_play_bots_view_prune_bot_views(&state->bots_view, context, ready);

    mano_play_bots_view_advance_entry_ages(
        &state->bots_view, mano_frame_metrics_dt(mano_frame_metrics_of(frame)));

    mano_bot_info_t *bot =
        mano_play_bots_view_select_bot(&state->bots_view, context);

    mano_play_bots_view_load_newest_page(&state->bots_view, driver, bot);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);
    // The body starts under the title divider, so neither the framed list nor
    // the conversation pane touches it; the footer keeps its own gap below.
    const float body_top = area.y + MANO_BOTS_WINDOW_TOP_GAP;

    const mano_rect_t body = {
        area.x,
        body_top,
        area.w,
        fmaxf(0.0F, footer.y - MANO_BOTS_FOOTER_GAP - body_top),
    };

    const mano_bots_body_boxes_t boxes = play_bots_boxes_for(body);

    mano_play_view_draw_bots_list(view, game, frame, boxes.list, ready,
                                  opacity);

    mano_play_view_draw_bots_buttons(view, game, frame, boxes.list,
                                     boxes.buttons_y, ready, opacity, bot);

    if (bot != NULL) {
        mano_bot_window_view_t *pane = mano_play_bots_view_at(
            &state->bots_view, state->bots_view.selected);

        mano_play_draw_conversation(frame, bot, pane, boxes.pane, ready,
                                    opacity, driver);
    } else {
        mano_play_draw_conversation_empty(frame, boxes.pane, opacity);
    }

    mano_play_view_draw_bots_footer(view, frame, bot, footer, opacity, ready);
    mano_dialog_window_destroy(shell);
}
