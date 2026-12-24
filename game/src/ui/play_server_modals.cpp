#include <algorithm>
#include <array>
#include <cstddef>
#include <ranges>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
constexpr float login_modal_width = 460.0F;
constexpr float login_modal_height = 184.0F;
constexpr float modal_footer_gap = 16.0F;
constexpr float kick_modal_width = 640.0F;
constexpr float kick_button_padding = 10.0F;
constexpr int kick_button_size = 14;
constexpr float kick_button_height = 26.0F;
constexpr float broadcast_modal_width = 460.0F;
constexpr float broadcast_modal_height = 184.0F;
} // namespace

/// Computes the kick dialog's height, list box and column widths from the
/// listed players and viewport.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param room Room state providing players, roles and history.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
kick_modal_layout play_view::layout_kick_modal(frame &frame,
                                               const play::room &room) {
    const auto listed = static_cast<std::size_t>(
        std::ranges::count_if(room.players, play_listed_player));

    const float rows_height = table_row_height * static_cast<float>(listed);

    const float fixed_body = table_gap + table_row_height + modal_footer_gap +
                             engine::ui::theme::modal_footer_height;

    const modal_list_layout modal = list_layout({
        .viewport_height = static_cast<float>(frame.metrics().dp_height()),
        .margin = play_modal_margin,
        .dialog_overhead =
            dialog_content_top + dialog_padding + engine::ui::theme::stroke,
        .fixed_body = fixed_body,
        .rows_height = rows_height,
        .header_height = table_gap + table_row_height,
        .footer_gap = modal_footer_gap,
    });

    const rect list_box{
        .x = 0.0F,
        .y = modal.list_y,
        .w = 0.0F,
        .h = modal.list_height,
    };

    const float content_width =
        engine::ui::widget_detail::scroll_content_width(list_box, rows_height);

    const std::string_view kick_label =
        engine::i18n::tr(engine::i18n::key::adminKickPlayer);

    const float kick_width =
        frame.surfaces().text().measure(
            kick_label, engine::ui::make_text_style(
                            kick_button_size, engine::ui::theme::body_text,
                            text_align::Left, 0.0F)) +
        ((kick_button_padding + engine::ui::theme::stroke) * 2.0F);

    // The action column never shrinks under the button it holds: a narrow
    // panel pays for it out of the text columns, which elide.
    const float action_width = std::max(kick_width, content_width * 0.16F);

    const std::array<float, 4> widths = player_table_columns({
        .row = content_width,
        .action = action_width,
        .include_action = true,
    });

    return {
        .modal = modal,
        .listed = listed,
        .rows_height = rows_height,
        .top = 0.0F,
        .list_box = list_box,
        .head = {},
        .footer = {},
        .content_width = content_width,
        .kick_width = kick_width,
        .widths = widths,
    };
}

void play_view::draw_login_modal(core::game &game, frame &frame, bool open,
                                 bool focus_input) {
    play_view &state = *this;
    const bool ready = open && state.admin_login().revealed();

    const dialog_window shell(frame,
                              {
                                  .width = login_modal_width,
                                  .height = login_modal_height,
                                  .margin = play_modal_margin,
                              },
                              engine::i18n::tr(engine::i18n::key::adminLogin),
                              state.admin_login().alpha(), ready);

    const float opacity = shell.alpha();
    const rect area = shell.content();

    const row_boxes row = split_row(area, area.y + row_gap);

    screen_helpers::field_label(
        frame, row.label, engine::i18n::tr(engine::i18n::key::adminPassword),
        opacity);

    if (focus_input) {
        frame.focus().set_focus_id(widget_key("play-admin-password"));
        frame.focus().set_focus_clicked(true);
    }

    form_helpers::password_field(frame, widget_key("play-admin-password"),
                                 row.control, state.admin_password(), 0,
                                 opacity);

    const rect footer{
        .x = area.x,
        .y = area.y + row_gap + engine::ui::row_height + modal_footer_gap,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonOk),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {.confirm_primary = false, .confirm_enabled = true, .opacity = opacity},
        widget_key("server-dialog-confirm"),
        widget_key("server-dialog-cancel"));

    if (!ready) {
        return;
    }

    bool submit = action == dialog_action::Confirm;

    if (enter_pressed(frame)) {
        submit = true;
    }

    if (submit) {
        if (play::driver *driver = game.active_play_driver()) {
            driver->submit_admin_login(state.admin_password());
            state.admin_password().clear();
            state.admin_modal_open() = false;
        }
    } else if (action == dialog_action::Cancel) {
        state.admin_password().clear();
        state.admin_modal_open() = false;
    }
}

void play_view::draw_broadcast_modal(core::game &game, frame &frame,
                                     bool open) {
    play_view &state = *this;
    const bool ready = open && state.broadcast().revealed();

    const dialog_window shell(
        frame,
        {
            .width = broadcast_modal_width,
            .height = broadcast_modal_height,
            .margin = play_modal_margin,
        },
        engine::i18n::tr(engine::i18n::key::adminBroadcastTitle),
        state.broadcast().alpha(), ready);

    const float opacity = shell.alpha();
    const rect area = shell.content();

    const row_boxes row = split_row(area, area.y + row_gap);

    screen_helpers::field_label(
        frame, row.label,
        engine::i18n::tr(engine::i18n::key::adminBroadcastText), opacity);

    frame.text_fields().text_input(widget_key("play-admin-broadcast-text"),
                                   row.control, state.broadcast_text(),
                                   net::chat_capacity - 1, false, opacity);

    const rect footer{
        .x = area.x,
        .y = area.y + row_gap + engine::ui::row_height + modal_footer_gap,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonConfirm),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {
            .confirm_primary = false,
            .confirm_enabled = !state.broadcast_text().empty(),
            .opacity = opacity,
        },
        widget_key("server-dialog-confirm"),
        widget_key("server-dialog-cancel"));

    if (!ready) {
        return;
    }

    bool submit = action == dialog_action::Confirm;

    if (enter_pressed(frame)) {
        submit = true;
    }

    if (submit && !state.broadcast_text().empty()) {
        if (play::driver *active = game.active_play_driver()) {
            if (play::room_driver *driver = active->as_room_driver()) {
                driver->submit_broadcast(state.broadcast_text());
            }

            state.broadcast_text().clear();
            state.broadcast_modal_open() = false;
        }
    } else if (action == dialog_action::Cancel) {
        state.broadcast_text().clear();
        state.broadcast_modal_open() = false;
    }
}

/// The kick dialog's four passes: layout, shell, listed rows and footer.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param open True while the dialog or overlay is open.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void play_view::draw_kick_modal(core::game &game, frame &frame, bool open) {
    play_view &state = *this;
    const play::room *room_ptr = game.active_play_room();

    if (room_ptr == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;
    const bool ready = open && state.kick().revealed();
    kick_modal_layout layout = layout_kick_modal(frame, room);

    // The authored width is the ideal: a viewport narrower than it takes the
    // panel's own measure, because an unclamped 640dp panel puts the Kick
    // column of a phone held upright off screen.
    const dialog_window shell(
        frame,
        {
            .width = kick_modal_width,
            .height = layout.modal.height,
            .margin = play_modal_margin,
        },
        engine::i18n::tr(engine::i18n::key::adminKickPlayer),
        state.kick().alpha(), ready);

    const float opacity = shell.alpha();
    const rect area = shell.content();

    layout.top = area.y + table_gap;
    layout.list_box.x = area.x;
    layout.list_box.w = area.w;

    layout.head = {
        .x = area.x,
        .y = layout.top,
        .w = layout.content_width,
        .h = table_row_height,
    };

    layout.footer = {
        .x = area.x,
        .y = area.y + layout.modal.footer_top,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    draw_kick_rows(game, frame, room, layout, ready, opacity);
    draw_kick_footer(frame, layout, ready, opacity);
}

void play_view::draw_kick_rows(core::game &game, frame &frame,
                               const play::room &room,
                               const kick_modal_layout &layout, bool ready,
                               float opacity) {
    play_view &state = *this;

    const std::array<std::string_view, 4> labels{
        engine::i18n::tr(engine::i18n::key::columnPlayer),
        engine::i18n::tr(engine::i18n::key::columnCharacter),
        engine::i18n::tr(engine::i18n::key::columnPing),
        std::string_view{},
    };

    play_player_table_helpers::draw_table_head(
        frame, layout.head,
        {.labels = labels, .widths = layout.widths, .left_count = 3}, opacity);

    // The offset is cleared by `reset_hidden_scrolls` in the panel pass, which
    // waits for the fade to leave the screen instead of snapping a list the
    // player is still watching back to its top.
    const widget_id scroll_id = widget_key("play-kick-scroll");

    const float offset =
        layout.listed > 0 ? frame.scrolling().scroll_area(
                                scroll_id, layout.list_box, layout.rows_height)
                          : 0.0F;

    float y = layout.list_box.y - offset;

    const std::string_view kick_label =
        engine::i18n::tr(engine::i18n::key::adminKickPlayer);

    for (const play::player &player : room.players) {
        if (!play_listed_player(player)) {
            continue;
        }

        const rect row{
            .x = layout.list_box.x,
            .y = y,
            .w = layout.content_width,
            .h = table_row_height,
        };

        play_player_table_helpers::draw_player_row(
            frame, row, layout.widths,
            {
                .player = display_player_name(player),
                .character = display_character_name(player),
                .ping = ui::ping_text(player.info.ping, state.ping_text()),
            },
            opacity);

        button_style kick_style;
        kick_style.font_size = kick_button_size;
        kick_style.alpha = opacity;

        const rect kick_box{
            .x = row.right() - layout.kick_width,
            .y = row.y + ((table_row_height - kick_button_height) * 0.5F),
            .w = layout.kick_width,
            .h = kick_button_height,
        };

        if (frame.buttons().button(
                widget_key("play-kick-player", player.info.id), kick_box,
                kick_label, kick_style) &&
            ready) {
            if (play::driver *driver = game.active_play_driver()) {
                driver->submit_kick(player.info.id);
            }
        }

        y += table_row_height;
    }

    if (layout.listed > 0) {
        frame.scrolling().scroll_area_end(
            scroll_id, layout.list_box,
            {.content_height = layout.rows_height, .offset = offset});
    }
}

void play_view::draw_kick_footer(frame &frame, const kick_modal_layout &layout,
                                 bool ready, float opacity) {
    play_view &state = *this;
    button_style close_style;
    close_style.alpha = opacity;

    if (frame.buttons().button(widget_key("play-kick-close"), layout.footer,
                               engine::i18n::tr(engine::i18n::key::commonClose),
                               close_style) &&
        ready) {
        state.kick_modal_open() = false;
    }
}
} // namespace manotete::game::ui
