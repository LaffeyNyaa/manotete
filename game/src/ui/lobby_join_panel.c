#include "manotete/game/ui/lobby_join_panel.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/lobby_dialogs.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_panel.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/server_list_page.h"
#include "manotete/game/ui/state_join.h"

#define MANO_JOIN_PANEL_PADDING 20.0F
#define MANO_JOIN_TOP_GAP 12.0F
#define MANO_JOIN_BUTTONS_GAP 16.0F
#define MANO_JOIN_BUTTON_GAP 10.0F
#define MANO_JOIN_BUTTON_HEIGHT 40.0F
#define MANO_JOIN_STATUS_PADDING 16.0F
#define MANO_JOIN_LINE_HEIGHT 22.0F
#define MANO_JOIN_THUMBNAIL_SIZE 200.0F
#define MANO_JOIN_THUMBNAIL_GAP 20.0F
#define MANO_JOIN_THUMBNAIL_RADIUS 10.0F
#define MANO_JOIN_PREVIEW_ROWS 3

static float variant_height(mano_lobby_join_variant_t variant) {
    switch (variant) {
    case MANO_LOBBY_JOIN_VARIANT_CONNECTING:
        return (MANO_JOIN_STATUS_PADDING * 2.0F) + MANO_JOIN_LINE_HEIGHT;
    case MANO_LOBBY_JOIN_VARIANT_FAILED:
        return (MANO_JOIN_STATUS_PADDING * 2.0F) + MANO_JOIN_LINE_HEIGHT +
               MANO_JOIN_BUTTONS_GAP + MANO_JOIN_BUTTON_HEIGHT;
    case MANO_LOBBY_JOIN_VARIANT_PREVIEW:
        return MANO_JOIN_THUMBNAIL_SIZE + MANO_JOIN_BUTTONS_GAP +
               MANO_JOIN_BUTTON_HEIGHT;
    default:
        return 0.0F;
    }
}

static mano_lobby_join_button_pair_t split_buttons(mano_rect_t content,
                                                   float top) {
    const float width = (content.w - MANO_JOIN_BUTTON_GAP) * 0.5F;

    return (mano_lobby_join_button_pair_t){
        .first = {.x = content.x,
                  .y = top,
                  .w = width,
                  .h = MANO_JOIN_BUTTON_HEIGHT},
        .second = {.x = content.x + width + MANO_JOIN_BUTTON_GAP,
                   .y = top,
                   .w = width,
                   .h = MANO_JOIN_BUTTON_HEIGHT},
    };
}

void mano_lobby_join_panel_reset_view(mano_join_state_t *view) {
    view->variant = MANO_LOBBY_JOIN_VARIANT_FORM;
    view->fade.current = 1.0F;
    view->fade.target = 1.0F;
    view->leave_pending = false;
    view->refreshed = false;
    view->click_timer = 0.0F;
    view->has_click_index = false;
    view->click_index = 0U;
}

void mano_lobby_join_panel_draw_connecting(const mano_frame_t *frame,
                                           mano_rect_t content, float opacity) {
    const char *text =
        mano_locale_tr(mano_locale_instance(), "netConnecting", 13);

    mano_screen_label(frame,
                      (mano_rect_t){.x = content.x,
                                    .y = content.y + MANO_JOIN_STATUS_PADDING,
                                    .w = content.w,
                                    .h = MANO_JOIN_LINE_HEIGHT},
                      text, strlen(text), MANO_THEME_BODY_SIZE,
                      mano_color_scaled_alpha(mano_theme_secondary, opacity),
                      MANO_TEXT_ALIGN_CENTER);
}

void mano_lobby_join_panel_draw_failed(const mano_game_t *game,
                                       mano_join_state_t *view,
                                       const mano_session_t *current,
                                       mano_rect_t content, float opacity) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const mano_session_context_t *context = mano_session_context(current);

    const char *fallback =
        mano_locale_tr(mano_locale_instance(), "netConnectionFailed",
                       sizeof("netConnectionFailed") - 1U);

    const char *text = fallback;

    if (context->error != NULL && context->error[0] != '\0') {
        const char *translated = mano_locale_tr(
            mano_locale_instance(), context->error, strlen(context->error));

        if (translated != NULL) {
            text = translated;
        }
    }

    if (text == NULL) {
        text = "";
    }

    mano_screen_label_elided(
        frame,
        (mano_rect_t){.x = content.x,
                      .y = content.y + MANO_JOIN_STATUS_PADDING,
                      .w = content.w,
                      .h = MANO_JOIN_LINE_HEIGHT},
        text, strlen(text), MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_error, opacity),
        MANO_TEXT_ALIGN_CENTER);

    const float top = content.y + (MANO_JOIN_STATUS_PADDING * 2.0F) +
                      MANO_JOIN_LINE_HEIGHT + MANO_JOIN_BUTTONS_GAP;

    const mano_button_style_t style = {.alpha = opacity};
    const char *back = mano_locale_tr(mano_locale_instance(), "commonBack", 10);

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("join-failed-back",
                            sizeof("join-failed-back") - 1U),
            (mano_rect_t){.x = content.x,
                          .y = top,
                          .w = content.w,
                          .h = MANO_JOIN_BUTTON_HEIGHT},
            back, strlen(back), &style)) {
        view->leave_pending = true;
    }
}

static void draw_thumbnail(mano_game_t *game, const mano_session_t *current,
                           mano_rect_t box, float opacity) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    const mano_session_context_t *context =
        mano_session_context((mano_session_t *)current);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_JOIN_THUMBNAIL_RADIUS);

    mano_draw_list_fill_rounded(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), box,
        mano_color_scaled_alpha(mano_theme_control, opacity), radius);

    if (context->thumbnail_path == NULL || context->thumbnail_path[0] == '\0') {
        const char *loading =
            mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

        mano_screen_label(
            frame, box, loading, strlen(loading), MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_CENTER);
    } else {
        const mano_image_t asset = mano_screen_host_load_image(
            mano_game_screens_ui(game), context->thumbnail_path,
            strlen(context->thumbnail_path));

        if (asset.texture != MANO_TEXTURE_NONE) {
            const mano_image_style_t style = {
                .tint = mano_color_scaled_alpha(mano_theme_body_text, opacity),
                .radius = radius,
                .cover = false,
            };

            mano_draw_list_image(
                mano_surface_painter_draw(mano_frame_surfaces(frame)),
                asset.texture, box, style, mano_image_aspect(&asset));
        }
    }

    mano_draw_list_stroke(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          box,
                          mano_color_scaled_alpha(mano_theme_border, opacity),
                          radius, MANO_THEME_STROKE);
}

static void draw_preview(mano_game_t *game, mano_join_state_t *view,
                         const mano_session_t *current, mano_rect_t content,
                         float opacity) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const mano_play_room_t *room = mano_session_room_const(current);

    const mano_rect_t thumbnail = {
        .x = content.x,
        .y = content.y,
        .w = MANO_JOIN_THUMBNAIL_SIZE,
        .h = MANO_JOIN_THUMBNAIL_SIZE,
    };

    draw_thumbnail(game, current, thumbnail, opacity);

    const float info_height =
        (float)MANO_JOIN_PREVIEW_ROWS * (MANO_JOIN_TOP_GAP + MANO_ROW_HEIGHT);

    const mano_rect_t info = {
        .x = thumbnail.x + thumbnail.w + MANO_JOIN_THUMBNAIL_GAP,
        .y = thumbnail.y + ((MANO_JOIN_THUMBNAIL_SIZE - info_height) * 0.5F),
        .w = content.w - MANO_JOIN_THUMBNAIL_SIZE - MANO_JOIN_THUMBNAIL_GAP,
        .h = info_height,
    };

    char *players =
        room != NULL ? mano_format_room_count(mano_play_room_people_count(room),
                                              (unsigned)room->capacity)
                           .text
                     : NULL;

    const char *values[MANO_JOIN_PREVIEW_ROWS] = {
        room != NULL && room->room_name != NULL ? room->room_name : "",
        room != NULL && room->map_name != NULL ? room->map_name : "",
        players != NULL ? players : "",
    };

    const char *keys[MANO_JOIN_PREVIEW_ROWS] = {
        "roomName",
        "mapName",
        "labelPlayers",
    };

    for (int index = 0; index < MANO_JOIN_PREVIEW_ROWS; ++index) {
        const float top =
            info.y + MANO_JOIN_TOP_GAP +
            ((float)index * (MANO_JOIN_TOP_GAP + MANO_ROW_HEIGHT));

        const char *key = keys[index];

        const char *label =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        const mano_form_field_row_t field = {
            .area = info,
            .top = top,
            .share = {.value = 0.32F},
            .label = label,
            .label_size = strlen(label),
            .opacity = opacity,
            .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
        };

        const mano_row_boxes_t row = mano_form_field_row_begin(frame, &field);

        mano_screen_label_elided(
            frame, row.control, values[index], strlen(values[index]),
            MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_body_text, opacity),
            MANO_TEXT_ALIGN_LEFT);
    }

    free(players);

    const mano_lobby_join_button_pair_t buttons = split_buttons(
        content, content.y + MANO_JOIN_THUMBNAIL_SIZE + MANO_JOIN_BUTTONS_GAP);

    const char *enter =
        mano_locale_tr(mano_locale_instance(), "commonEnter", 11);

    const char *cancel =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_button_style_t primary = {.primary = true, .alpha = opacity};
    const mano_button_style_t cancel_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("join-enter", 10),
            buttons.first, enter, strlen(enter), &primary)) {
        mano_server_browser_cancel(mano_game_server_browser(game));
        mano_game_set_screen(game, MANO_SCREEN_ROLE_SELECT);
    } else if (mano_button_widget_button(
                   mano_frame_buttons(frame),
                   mano_widget_key("join-preview-cancel", 19), buttons.second,
                   cancel, strlen(cancel), &cancel_style)) {
        view->leave_pending = true;
    }
}

void mano_lobby_join_panel_advance_view(const mano_game_t *game,
                                        mano_join_state_t *view, int wanted,
                                        float delta) {
    if (mano_game_session(game) == NULL &&
        view->variant != MANO_LOBBY_JOIN_VARIANT_FORM && !view->leave_pending) {
        mano_lobby_join_panel_reset_view(view);
    }

    mano_fade_sync(&view->fade,
                   view->leave_pending ? false : view->variant == wanted);

    mano_fade_advance(&view->fade, delta);

    if (view->leave_pending && !mano_fade_visible(&view->fade)) {
        // The preview or failed connection is being dismissed: release the
        // session so the next attempt starts from a clean form.
        mano_game_lobby_leave(game);
        view->leave_pending = false;
        view->variant = MANO_LOBBY_JOIN_VARIANT_FORM;
        mano_fade_reset(&view->fade);
        mano_fade_sync(&view->fade, true);
        view->refreshed = false;
        mano_server_list_page_refresh(game);
    } else if (!view->leave_pending && view->variant != wanted &&
               !mano_fade_visible(&view->fade)) {
        view->variant = wanted;
        mano_fade_reset(&view->fade);
        mano_fade_sync(&view->fade, true);
    }
}

void mano_lobby_join_panel_draw_joined_panel(const mano_game_t *game,
                                             const mano_join_state_t *view,
                                             const mano_frame_t *frame,
                                             mano_lobby_join_variant_t shown,
                                             float opacity) {
    mano_session_t *current = mano_game_session(game);

    const mano_rect_t panel =
        mano_lobby_panel_box(frame, (mano_lobby_panel_measure_t){
                                        .content_height = variant_height(shown),
                                        .padding = MANO_JOIN_PANEL_PADDING,
                                    });

    mano_lobby_panel_draw(frame, panel, opacity);

    const mano_rect_t content =
        mano_lobby_panel_content(panel, MANO_JOIN_PANEL_PADDING);

    if (shown == MANO_LOBBY_JOIN_VARIANT_CONNECTING) {
        mano_lobby_join_panel_draw_connecting(frame, content, opacity);
    } else if (shown == MANO_LOBBY_JOIN_VARIANT_PREVIEW && current != NULL) {
        draw_preview(game, view, current, content, opacity);
    } else if (shown == MANO_LOBBY_JOIN_VARIANT_FAILED && current != NULL) {
        mano_lobby_join_panel_draw_failed(game, view, current, content,
                                          opacity);
    }
}

void mano_lobby_join_panel_draw_server_dialogs(const mano_game_t *game,
                                               const mano_frame_t *frame,
                                               const mano_join_state_t *view) {
    const mano_focus_state_t *focus = mano_frame_focus(frame);
    const bool interactive = !mano_focus_state_blocked(focus);

    if (mano_fade_alive(&view->add_modal)) {
        mano_lobby_host_draw_server_add_dialog(
            mano_game_lobby_ui(game), frame, mano_fade_alpha(&view->add_modal),
            interactive && mano_fade_revealed(&view->add_modal));
    }

    if (mano_fade_alive(&view->delete_modal)) {
        mano_lobby_host_draw_server_delete_dialog(
            mano_game_lobby_ui(game), frame,
            mano_fade_alpha(&view->delete_modal),
            interactive && mano_fade_revealed(&view->delete_modal));
    }
}
