#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/screen.h"

#define MANO_PLAY_LOGIN_MODAL_WIDTH 460.0F
#define MANO_PLAY_LOGIN_MODAL_HEIGHT 184.0F
#define MANO_PLAY_MODAL_FOOTER_GAP 16.0F
#define MANO_PLAY_KICK_MODAL_WIDTH 640.0F
#define MANO_PLAY_KICK_BUTTON_PADDING 10.0F
#define MANO_PLAY_KICK_BUTTON_SIZE 14
#define MANO_PLAY_KICK_BUTTON_HEIGHT 26.0F
#define MANO_PLAY_BROADCAST_MODAL_WIDTH 460.0F
#define MANO_PLAY_BROADCAST_MODAL_HEIGHT 184.0F

static mano_play_kick_modal_layout_t
play_layout_kick_modal(mano_frame_t *frame, const mano_play_room_t *room) {
    size_t listed = 0U;

    for (size_t index = 0U; index < room->players.count; ++index) {
        if (mano_play_listed_player(&room->players.items[index])) {
            ++listed;
        }
    }

    const float rows_height = MANO_PLAY_TABLE_ROW_HEIGHT * (float)listed;

    const float fixed_body = MANO_PLAY_TABLE_GAP + MANO_PLAY_TABLE_ROW_HEIGHT +
                             MANO_PLAY_MODAL_FOOTER_GAP +
                             MANO_THEME_MODAL_FOOTER_HEIGHT;

    const mano_modal_list_layout_t modal =
        mano_modal_list_layout((mano_modal_layout_input_t){
            .viewport_height = (float)mano_frame_metrics_dp_height(
                mano_frame_metrics_of(frame)),
            .margin = MANO_PLAY_MODAL_MARGIN,
            .dialog_overhead = MANO_FORM_DIALOG_CONTENT_TOP +
                               MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE,
            .fixed_body = fixed_body,
            .rows_height = rows_height,
            .header_height = MANO_PLAY_TABLE_GAP + MANO_PLAY_TABLE_ROW_HEIGHT,
            .footer_gap = MANO_PLAY_MODAL_FOOTER_GAP,
        });

    const char *kick_label = mano_play_tr("adminKickPlayer");

    const mano_text_style_t style =
        mano_make_text_style(MANO_PLAY_KICK_BUTTON_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float kick_width =
        mano_text_engine_measure(
            mano_surface_painter_text(mano_frame_surfaces(frame)), kick_label,
            strlen(kick_label), &style) +
        ((MANO_PLAY_KICK_BUTTON_PADDING + MANO_THEME_STROKE) * 2.0F);

    return (mano_play_kick_modal_layout_t){
        .height = modal.height,
        .list_height = modal.list_height,
        .list_y = modal.list_y,
        .footer_top = modal.footer_top,
        .listed = listed,
        .rows_height = rows_height,
        .kick_width = kick_width,
    };
}

void mano_play_view_draw_login_modal(mano_play_view_t *view,
                                     const mano_game_t *game,
                                     const mano_frame_t *frame, bool open,
                                     bool focus_input) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const bool ready = open && mano_fade_revealed(&state->admin_login);
    const char *title = mano_play_tr("adminLogin");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_LOGIN_MODAL_WIDTH,
            .height = MANO_PLAY_LOGIN_MODAL_HEIGHT,
            .margin = MANO_PLAY_MODAL_MARGIN,
        },
        title, strlen(title), mano_fade_alpha(&state->admin_login), ready);

    if (shell == NULL) {
        return;
    }

    const float opacity = mano_dialog_window_alpha(shell);
    const mano_rect_t area = mano_dialog_window_content(shell);

    const mano_row_boxes_t row = mano_form_split_row(
        area, area.y + MANO_FORM_ROW_GAP, (mano_row_share_t){0.0F});

    const char *label = mano_play_tr("adminPassword");

    mano_screen_field_label(frame, row.label, label, strlen(label), opacity,
                            0.0F);

    const mano_widget_id_t password_id = mano_widget_key(
        "play-admin-password", sizeof("play-admin-password") - 1U);

    if (focus_input) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), password_id);
        mano_focus_state_set_focus_clicked(mano_frame_focus(frame), true);
    }

    (void)mano_form_password_field(frame, password_id, row.control,
                                   &state->admin_password, 0U, opacity);

    const mano_rect_t footer = {
        area.x,
        area.y + MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT +
            MANO_PLAY_MODAL_FOOTER_GAP,
        area.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const char *confirm = mano_play_tr("commonOk");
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
            .confirm_enabled = true,
            .opacity = opacity,
        },
        mano_widget_key("server-dialog-confirm",
                        sizeof("server-dialog-confirm") - 1U),
        mano_widget_key("server-dialog-cancel",
                        sizeof("server-dialog-cancel") - 1U));

    if (!ready) {
        mano_dialog_window_destroy(shell);
        return;
    }

    bool submit = action == MANO_DIALOG_ACTION_CONFIRM ||
                  mano_screen_enter_pressed(frame);

    if (submit) {
        const mano_play_driver_t *driver =
            mano_game_active_play_driver_const(game);

        if (driver != NULL) {
            const char *password = mano_play_text_cstr(&state->admin_password);

            mano_play_driver_submit_admin_login(driver, password,
                                                state->admin_password.size);

            (void)mano_play_text_clear(&state->admin_password);
            state->admin_modal_open = false;
        }
    } else if (action == MANO_DIALOG_ACTION_CANCEL) {
        (void)mano_play_text_clear(&state->admin_password);
        state->admin_modal_open = false;
    }

    mano_dialog_window_destroy(shell);
}

void mano_play_view_draw_broadcast_modal(mano_play_view_t *view,
                                         const mano_game_t *game,
                                         const mano_frame_t *frame, bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const bool ready = open && mano_fade_revealed(&state->broadcast);
    const char *title = mano_play_tr("adminBroadcastTitle");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_BROADCAST_MODAL_WIDTH,
            .height = MANO_PLAY_BROADCAST_MODAL_HEIGHT,
            .margin = MANO_PLAY_MODAL_MARGIN,
        },
        title, strlen(title), mano_fade_alpha(&state->broadcast), ready);

    if (shell == NULL) {
        return;
    }

    const float opacity = mano_dialog_window_alpha(shell);
    const mano_rect_t area = mano_dialog_window_content(shell);

    const mano_row_boxes_t row = mano_form_split_row(
        area, area.y + MANO_FORM_ROW_GAP, (mano_row_share_t){0.0F});

    const char *label = mano_play_tr("adminBroadcastText");

    mano_screen_field_label(frame, row.label, label, strlen(label), opacity,
                            0.0F);

    (void)mano_text_field_widget_text_input(
        mano_frame_text_fields(frame),
        mano_widget_key("play-admin-broadcast-text",
                        sizeof("play-admin-broadcast-text") - 1U),
        row.control, &state->broadcast_text, MANO_NET_CHAT_CAPACITY - 1U, false,
        opacity, MANO_TEXT_CHARSET_ANY);

    const mano_rect_t footer = {
        area.x,
        area.y + MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT +
            MANO_PLAY_MODAL_FOOTER_GAP,
        area.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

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
            .confirm_primary = false,
            .confirm_enabled = state->broadcast_text.size > 0U,
            .opacity = opacity,
        },
        mano_widget_key("server-dialog-confirm",
                        sizeof("server-dialog-confirm") - 1U),
        mano_widget_key("server-dialog-cancel",
                        sizeof("server-dialog-cancel") - 1U));

    if (!ready) {
        mano_dialog_window_destroy(shell);
        return;
    }

    bool submit = action == MANO_DIALOG_ACTION_CONFIRM ||
                  mano_screen_enter_pressed(frame);

    if (submit && state->broadcast_text.size > 0U) {
        const mano_play_driver_t *active =
            mano_game_active_play_driver_const(game);

        const mano_play_room_driver_t *driver =
            mano_play_driver_as_room_driver(active);

        if (driver != NULL) {
            const char *text = mano_play_text_cstr(&state->broadcast_text);

            mano_play_room_driver_submit_broadcast(driver, text,
                                                   state->broadcast_text.size);

            (void)mano_play_text_clear(&state->broadcast_text);
            state->broadcast_modal_open = false;
        }
    } else if (action == MANO_DIALOG_ACTION_CANCEL) {
        (void)mano_play_text_clear(&state->broadcast_text);
        state->broadcast_modal_open = false;
    }

    mano_dialog_window_destroy(shell);
}

static void play_draw_kick_rows(mano_play_view_t *view, mano_game_t *game,
                                mano_frame_t *frame,
                                const mano_play_room_t *room,
                                const mano_play_kick_modal_layout_t *layout,
                                bool ready, float opacity) {
    const char *const labels[4] = {
        mano_play_tr("columnPlayer"),
        mano_play_tr("columnCharacter"),
        mano_play_tr("columnPing"),
        "",
    };

    const mano_play_table_columns_t columns = {
        .labels = labels,
        .widths = (float *)layout->widths,
        .count = 4U,
        .left_count = 3,
    };

    mano_play_player_table_draw_head(frame, layout->head, columns, opacity);

    // The offset is cleared by `reset_hidden_scrolls` in the panel pass, which
    // waits for the fade to leave the screen instead of snapping a list the
    // player is still watching back to its top.
    const mano_widget_id_t scroll_id =
        mano_widget_key("play-kick-scroll", sizeof("play-kick-scroll") - 1U);

    const float offset =
        layout->listed > 0U
            ? mano_scroll_widget_area(mano_frame_scrolling(frame), scroll_id,
                                      layout->list_box, layout->rows_height)
            : 0.0F;

    float y = layout->list_box.y - offset;
    const char *kick_label = mano_play_tr("adminKickPlayer");
    const size_t kick_size = strlen(kick_label);
    (void)view;

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        if (!mano_play_listed_player(player)) {
            continue;
        }

        const mano_rect_t row = {
            layout->list_box.x,
            y,
            layout->content_width,
            MANO_PLAY_TABLE_ROW_HEIGHT,
        };

        char ping[64];

        const mano_play_player_row_text_t text = {
            .player = mano_play_display_player_name(player),
            .character = mano_play_display_character_name(player),
            .ping = mano_play_player_table_ping_text(player->info.ping, ping,
                                                     sizeof(ping)),
        };

        mano_play_player_table_draw_row(frame, row, layout->widths, text,
                                        opacity);

        const mano_button_style_t kick_style = {
            .font_size = MANO_PLAY_KICK_BUTTON_SIZE,
            .alpha = opacity,
        };

        const mano_rect_t kick_box = {
            mano_rect_right(row) - layout->kick_width,
            row.y +
                ((MANO_PLAY_TABLE_ROW_HEIGHT - MANO_PLAY_KICK_BUTTON_HEIGHT) *
                 0.5F),
            layout->kick_width,
            MANO_PLAY_KICK_BUTTON_HEIGHT,
        };

        if (mano_button_widget_button(
                mano_frame_buttons(frame),
                mano_widget_key_index("play-kick-player",
                                      sizeof("play-kick-player") - 1U,
                                      player->info.id),
                kick_box, kick_label, kick_size, &kick_style) &&
            ready) {
            const mano_play_driver_t *driver =
                mano_game_active_play_driver_const(game);

            if (driver != NULL) {
                mano_play_driver_submit_kick(driver, player->info.id);
            }
        }

        y += MANO_PLAY_TABLE_ROW_HEIGHT;
    }

    if (layout->listed > 0U) {
        mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id,
                                    layout->list_box,
                                    (mano_scroll_view_t){
                                        .content_height = layout->rows_height,
                                        .offset = offset,
                                    },
                                    opacity);
    }
}

static void play_draw_kick_footer(mano_play_view_t *view, mano_frame_t *frame,
                                  const mano_play_kick_modal_layout_t *layout,
                                  bool ready, float opacity) {
    const char *close_label = mano_play_tr("commonClose");
    const mano_button_style_t close_style = {.alpha = opacity};

    if (mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("play-kick-close", sizeof("play-kick-close") - 1U),
            layout->footer, close_label, strlen(close_label), &close_style) &&
        ready) {
        mano_play_view_state(view)->kick_modal_open = false;
    }
}

void mano_play_view_draw_kick_modal(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame, bool open) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    const bool ready = open && mano_fade_revealed(&state->kick);
    mano_play_kick_modal_layout_t layout = play_layout_kick_modal(frame, room);
    const char *title = mano_play_tr("adminKickPlayer");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){
            .width = MANO_PLAY_KICK_MODAL_WIDTH,
            .height = layout.height,
            .margin = MANO_PLAY_MODAL_MARGIN,
        },
        title, strlen(title), mano_fade_alpha(&state->kick), ready);

    if (shell == NULL) {
        return;
    }

    const float opacity = mano_dialog_window_alpha(shell);
    const mano_rect_t area = mano_dialog_window_content(shell);
    layout.top = area.y + MANO_PLAY_TABLE_GAP;

    layout.list_box = (mano_rect_t){
        area.x,
        layout.top + MANO_PLAY_TABLE_ROW_HEIGHT,
        area.w,
        layout.list_height,
    };

    layout.content_width =
        mano_scroll_content_width(layout.list_box, layout.rows_height);

    // The action column never shrinks under the button it holds: a narrow
    // panel pays for it out of the text columns, which elide.
    const float action_width =
        fmaxf(layout.kick_width, layout.content_width * 0.16F);

    (void)mano_play_player_table_columns(
        (mano_play_player_table_width_t){
            .row = layout.content_width,
            .action = action_width,
            .include_action = true,
        },
        layout.widths);

    layout.head = (mano_rect_t){
        area.x,
        layout.top,
        layout.content_width,
        MANO_PLAY_TABLE_ROW_HEIGHT,
    };

    layout.footer = (mano_rect_t){
        area.x,
        mano_rect_bottom(layout.list_box) + MANO_PLAY_MODAL_FOOTER_GAP,
        area.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    play_draw_kick_rows(view, game, frame, room, &layout, ready, opacity);
    play_draw_kick_footer(view, frame, &layout, ready, opacity);
    mano_dialog_window_destroy(shell);
}
