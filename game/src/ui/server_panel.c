#include "manotete/game/ui/server_panel.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/play/room_types.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"

static const mano_play_room_t *active_room(mano_game_t *game) {
    const mano_session_t *session = mano_game_session(game);
    return session != NULL ? mano_session_room_const(session) : NULL;
}

void mano_server_panel_draw_server_thumb(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t box, float opacity) {
    const mano_play_room_t *room = active_room(game);
    const char *thumbnail = room != NULL ? room->map.thumbnail : NULL;

    const mano_panel_look_t look = {
        .face = mano_theme_control,
        .line = mano_theme_border,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), box, look,
                                       opacity);

    if (thumbnail == NULL || thumbnail[0] == '\0') {
        const char *loading =
            mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

        mano_screen_label(
            frame, mano_rect_inset_uniform(box, MANO_THEME_STROKE), loading,
            strlen(loading), MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_CENTER);

        return;
    }

    const mano_image_t image = mano_screen_host_load_image(
        mano_game_screens_ui(game), thumbnail, strlen(thumbnail));

    if (image.texture == MANO_TEXTURE_NONE) {
        const char *loading =
            mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

        mano_screen_label(
            frame, mano_rect_inset_uniform(box, MANO_THEME_STROKE), loading,
            strlen(loading), MANO_THEME_BODY_SIZE,
            mano_color_scaled_alpha(mano_theme_secondary, opacity),
            MANO_TEXT_ALIGN_CENTER);

        return;
    }

    const mano_image_style_t image_style = {
        .tint = mano_color_scaled_alpha(mano_theme_body_text, opacity),
        .radius = mano_uniform_corners(0.0F),
        .cover = true,
    };

    mano_screen_draw_image(frame, &image, box, image_style);
}

void mano_server_panel_draw_server_summary(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_rect_t body, float opacity) {
    const mano_play_room_t *room = active_room(game);

    const mano_rect_t thumb = {
        .x = body.x,
        .y = body.y,
        .w = MANO_SERVER_THUMB_SIZE,
        .h = MANO_SERVER_THUMB_SIZE,
    };

    mano_server_panel_draw_server_thumb(game, frame, thumb, opacity);

    const float lines_height = MANO_SERVER_LINE_HEIGHT * 3.0F;
    const float info_x = thumb.x + thumb.w + MANO_SERVER_INFO_GAP;
    const float info_width = body.x + body.w - info_x;
    float y = body.y + ((MANO_SERVER_THUMB_SIZE - lines_height) * 0.5F);

    char *players =
        room != NULL ? mano_format_room_count(mano_play_room_people_count(room),
                                              (unsigned)room->capacity)
                           .text
                     : NULL;

    const char *values[3] = {
        room != NULL && room->room_name != NULL ? room->room_name : "",
        room != NULL && room->map_name != NULL ? room->map_name : "",
        players != NULL ? players : "",
    };

    const char *keys[3] = {"roomName", "mapName", "labelPlayers"};

    for (int index = 0; index < 3; ++index) {
        const char *key = keys[index];

        const char *label =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        const mano_rect_t label_box = {
            .x = info_x,
            .y = y,
            .w = MANO_SERVER_LABEL_WIDTH,
            .h = MANO_SERVER_LINE_HEIGHT,
        };

        mano_screen_field_label(frame, label_box, label, strlen(label), opacity,
                                MANO_SCREEN_FIELD_CAPTION_SHIFT);

        mano_screen_label_elided(
            frame,
            (mano_rect_t){.x = info_x + MANO_SERVER_LABEL_WIDTH,
                          .y = y,
                          .w = info_width > MANO_SERVER_LABEL_WIDTH
                                   ? info_width - MANO_SERVER_LABEL_WIDTH
                                   : 0.0F,
                          .h = MANO_SERVER_LINE_HEIGHT},
            values[index], strlen(values[index]), MANO_THEME_SECTION_SIZE,
            mano_color_scaled_alpha(mano_theme_body_text, opacity),
            MANO_TEXT_ALIGN_LEFT);

        y += MANO_SERVER_LINE_HEIGHT;
    }

    free(players);
}

float mano_server_panel_draw_common_admin_buttons(
    const mano_frame_t *frame, mano_play_view_state_t *state,
    const mano_play_room_t *room, mano_rect_t body,
    mano_play_admin_column_metrics_t metrics) {
    const mano_button_style_t style = {
        .font_size = MANO_SERVER_ADMIN_BUTTON_SIZE,
        .alpha = metrics.opacity,
    };

    const bool admin_logged = room != NULL && room->admin_logged;

    const char *labels[4] = {
        mano_locale_tr(mano_locale_instance(), "adminLogin", 10),
        mano_locale_tr(mano_locale_instance(), "adminKickPlayer", 15),
        mano_locale_tr(mano_locale_instance(), "adminBroadcast", 14),
        mano_locale_tr(mano_locale_instance(), "itemsAdminTitle", 15),
    };

    const char *ids[4] = {
        "play-admin-login",
        "play-admin-kick",
        "play-admin-broadcast",
        "play-admin-items",
    };

    float y = body.y - metrics.offset;

    for (int index = 0; index < 4; ++index) {
        const mano_button_style_t entry_style = {
            .font_size = MANO_SERVER_ADMIN_BUTTON_SIZE,
            .alpha = metrics.opacity,
            .disabled = index > 0 && !admin_logged,
        };

        const bool pressed = mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key(ids[index], strlen(ids[index])),
            (mano_rect_t){.x = body.x,
                          .y = y,
                          .w = metrics.column_width,
                          .h = MANO_SERVER_ADMIN_BUTTON_HEIGHT},
            labels[index], strlen(labels[index]), &entry_style);

        if (pressed) {
            switch (index) {
            case 0:
                state->admin_modal_open = true;
                break;
            case 1:
                if (admin_logged) {
                    state->kick_modal_open = true;
                }

                break;
            case 2:
                if (admin_logged) {
                    state->broadcast_modal_open = true;
                }

                break;
            default:
                if (admin_logged) {
                    state->items_admin.items_open = true;
                }

                break;
            }
        }

        y += MANO_SERVER_ADMIN_BUTTON_HEIGHT + MANO_SERVER_ADMIN_BUTTON_GAP;
    }

    (void)style;
    return y;
}

void mano_server_panel_draw_optional_admin_buttons(
    const mano_frame_t *frame, mano_play_view_state_t *state,
    const mano_play_room_t *room, const mano_play_room_driver_t *driver,
    mano_rect_t body, mano_play_admin_column_metrics_t metrics, float next_y) {
    const bool admin_logged = room != NULL && room->admin_logged;
    float y = next_y;

    if (driver != NULL && mano_play_room_driver_script_available(driver)) {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "playScriptTitle", 15);

        const mano_button_style_t style = {
            .font_size = MANO_SERVER_ADMIN_BUTTON_SIZE,
            .alpha = metrics.opacity,
            .disabled = !admin_logged,
        };

        if (mano_button_widget_button(
                mano_frame_buttons(frame),
                mano_widget_key("play-admin-script",
                                sizeof("play-admin-script") - 1U),
                (mano_rect_t){.x = body.x,
                              .y = y,
                              .w = metrics.column_width,
                              .h = MANO_SERVER_ADMIN_BUTTON_HEIGHT},
                label, strlen(label), &style) &&
            admin_logged) {
            state->script_panel.entries.count = 0U;
        }

        y += MANO_SERVER_ADMIN_BUTTON_HEIGHT + MANO_SERVER_ADMIN_BUTTON_GAP;
    }

    if (driver != NULL && mano_play_room_driver_bots_available(driver)) {
        const char *label =
            mano_locale_tr(mano_locale_instance(), "botsTitle", 9);

        const mano_button_style_t style = {
            .font_size = MANO_SERVER_ADMIN_BUTTON_SIZE,
            .alpha = metrics.opacity,
            .disabled = !admin_logged,
        };

        if (mano_button_widget_button(
                mano_frame_buttons(frame),
                mano_widget_key("play-admin-bots", 15),
                (mano_rect_t){.x = body.x,
                              .y = y,
                              .w = metrics.column_width,
                              .h = MANO_SERVER_ADMIN_BUTTON_HEIGHT},
                label, strlen(label), &style) &&
            admin_logged) {
            state->bots_open = true;
            mano_play_room_driver_request_bot_list(driver);
        }
    }
}
