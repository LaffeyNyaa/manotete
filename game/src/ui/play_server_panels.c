#include <math.h>
#include <string.h>

#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/server_panel.h"

void mano_play_view_draw_server_table(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame,
                                      mano_rect_t body, float opacity) {
    (void)view;
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const float top = body.y + MANO_SERVER_THUMB_SIZE + MANO_PLAY_TABLE_GAP;

    size_t listed = 0U;

    for (size_t index = 0; index < room->players.count; ++index) {
        if (mano_play_listed_player(&room->players.items[index])) {
            ++listed;
        }
    }

    const mano_rect_t rows = {
        body.x,
        top + MANO_PLAY_TABLE_ROW_HEIGHT,
        body.w,
        fmaxf(0.0F,
              mano_rect_bottom(body) - (top + MANO_PLAY_TABLE_ROW_HEIGHT)),
    };

    const float content_height = MANO_PLAY_TABLE_ROW_HEIGHT * (float)listed;

    const mano_widget_id_t scroll_id = mano_widget_key(
        "play-server-scroll", sizeof("play-server-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, rows, content_height);

    const float row_width = mano_scroll_content_width(rows, content_height);
    float widths[4];

    (void)mano_play_player_table_columns(
        (mano_play_player_table_width_t){
            .row = row_width,
            .action = 0.0F,
            .include_action = false,
        },
        widths);

    const char *labels[3] = {
        mano_play_tr("columnPlayer"),
        mano_play_tr("columnCharacter"),
        mano_play_tr("columnPing"),
    };

    const mano_play_table_columns_t columns = {
        .labels = labels,
        .widths = widths,
        .count = 3U,
        .left_count = 3,
    };

    const mano_rect_t head = {
        body.x,
        top,
        row_width,
        MANO_PLAY_TABLE_ROW_HEIGHT,
    };

    mano_play_player_table_draw_head(frame, head, columns, opacity);

    float y = rows.y - offset;

    for (size_t index = 0; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        if (!mano_play_listed_player(player)) {
            continue;
        }

        char ping[64];

        const mano_rect_t row = {
            body.x,
            y,
            row_width,
            MANO_PLAY_TABLE_ROW_HEIGHT,
        };

        const mano_play_player_row_text_t text = {
            .player = mano_play_display_player_name(player),
            .character = mano_play_display_character_name(player),
            .ping = mano_play_player_table_ping_text(player->info.ping, ping,
                                                     sizeof(ping)),
        };

        mano_play_player_table_draw_row(frame, row, widths, text, opacity);
        y += MANO_PLAY_TABLE_ROW_HEIGHT;
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, rows,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);
}

void mano_play_view_draw_server(mano_play_view_t *view, mano_game_t *game,
                                mano_frame_t *frame, float opacity) {
    const mano_rect_t body = mano_play_overlay_body(frame);
    mano_server_panel_draw_server_summary(game, frame, body, opacity);
    mano_play_view_draw_server_table(view, game, frame, body, opacity);
}

void mano_play_view_draw_admin_entries(
    mano_play_view_t *view, const mano_frame_t *frame,
    const mano_play_room_t *room, const mano_play_room_driver_t *driver,
    mano_rect_t body, mano_play_admin_column_metrics_t metrics) {
    const float next_y = mano_server_panel_draw_common_admin_buttons(
        frame, mano_play_view_state(view), room, body, metrics);

    mano_server_panel_draw_optional_admin_buttons(
        frame, mano_play_view_state(view), room, driver, body, metrics, next_y);
}

void mano_play_view_draw_admin(mano_play_view_t *view, mano_game_t *game,
                               mano_frame_t *frame, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const mano_play_driver_t *play_driver =
        mano_game_active_play_driver_const(game);

    mano_play_room_driver_t *driver =
        mano_play_driver_as_room_driver(play_driver);

    const mano_rect_t body = mano_play_overlay_body(frame);

    // The fading login, kick, broadcast and bots windows draw above this
    // panel, so the panel must stay quiet while any of them is still visible.
    mano_input_block_t *modal_guard = NULL;

    if (mano_play_fade_visible(&state->admin_login) ||
        mano_play_fade_visible(&state->kick) ||
        mano_play_fade_visible(&state->broadcast) ||
        mano_play_fade_visible(&state->bots) ||
        mano_play_fade_visible(&state->bots_add) ||
        mano_play_fade_visible(&state->script_panel.fade) ||
        mano_play_fade_visible(&state->items_admin.items)) {
        modal_guard = mano_input_block_create(frame);
    }

    const bool script_entry =
        driver != NULL && mano_play_room_driver_script_available(driver);

    const bool bots_entry =
        driver != NULL && mano_play_room_driver_bots_available(driver);

    const float entry_count =
        4.0F + (script_entry ? 1.0F : 0.0F) + (bots_entry ? 1.0F : 0.0F);

    const float content_height =
        (entry_count * MANO_SERVER_ADMIN_BUTTON_HEIGHT) +
        ((entry_count - 1.0F) * MANO_SERVER_ADMIN_BUTTON_GAP);

    const mano_widget_id_t scroll_id =
        mano_widget_key("play-admin-scroll", sizeof("play-admin-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, body, content_height);

    const float column_width = mano_scroll_content_width(body, content_height);

    mano_play_view_draw_admin_entries(view, frame, room, driver, body,
                                      (mano_play_admin_column_metrics_t){
                                          .column_width = column_width,
                                          .offset = offset,
                                          .opacity = opacity,
                                      });

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = content_height,
                                    .offset = offset,
                                },
                                opacity);

    mano_input_block_destroy(modal_guard);
}
