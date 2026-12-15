#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/form.h"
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

void draw_login_modal(core::state &game, frame_state &frame, play_state &state,
                      bool open, bool focus_input) {
    const float opacity = engine::ui::modal_alpha(state.admin_login.current);

    const bool ready = open && state.admin_login.current >= 1.0F &&
                       state.admin_login.target >= 1.0F;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const rect box =
        engine::ui::panel_box(frame, {
                                         .width = login_modal_width,
                                         .height = login_modal_height,
                                         .margin = play_modal_margin,
                                     });

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::adminLogin), opacity);

    const row_boxes row = split_row(area, area.y + row_gap);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::adminPassword), opacity);

    if (focus_input) {
        frame.focus_id = widget_key("play-admin-password");
        frame.focus_clicked = true;
    }

    password_field(frame, widget_key("play-admin-password"), row.control,
                   state.admin_password, 0, opacity);

    const rect footer{
        .x = area.x,
        .y = area.y + row_gap + engine::ui::row_height + modal_footer_gap,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action = dialog_footer(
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
        if (play::driver *driver = core::active_play_driver(game)) {
            driver->submit_admin_login(state.admin_password);
            state.admin_password.clear();
            state.admin_modal_open = false;
        }
    } else if (action == dialog_action::Cancel) {
        state.admin_password.clear();
        state.admin_modal_open = false;
    }
}

void draw_broadcast_modal(core::state &game, frame_state &frame,
                          play_state &state, bool open) {
    const float opacity = engine::ui::modal_alpha(state.broadcast.current);

    const bool ready = open && state.broadcast.current >= 1.0F &&
                       state.broadcast.target >= 1.0F;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const rect box =
        engine::ui::panel_box(frame, {
                                         .width = broadcast_modal_width,
                                         .height = broadcast_modal_height,
                                         .margin = play_modal_margin,
                                     });

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::adminBroadcastTitle),
        opacity);

    const row_boxes row = split_row(area, area.y + row_gap);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::adminBroadcastText),
                opacity);

    engine::ui::text_input(frame, widget_key("play-admin-broadcast-text"),
                           row.control, state.broadcast_text,
                           net::chat_capacity - 1, false, opacity);

    const rect footer{
        .x = area.x,
        .y = area.y + row_gap + engine::ui::row_height + modal_footer_gap,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action = dialog_footer(
        frame, footer,
        {
            .confirm = engine::i18n::tr(engine::i18n::key::commonConfirm),
            .cancel = engine::i18n::tr(engine::i18n::key::commonCancel),
        },
        {
            .confirm_primary = false,
            .confirm_enabled = !state.broadcast_text.empty(),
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

    if (submit && !state.broadcast_text.empty()) {
        if (play::driver *driver = core::active_play_driver(game)) {
            driver->submit_broadcast(state.broadcast_text);
            state.broadcast_text.clear();
            state.broadcast_modal_open = false;
        }
    } else if (action == dialog_action::Cancel) {
        state.broadcast_text.clear();
        state.broadcast_modal_open = false;
    }
}

void draw_kick_modal(core::state &game, frame_state &frame, play_state &state,
                     bool open) {
    const float opacity = engine::ui::modal_alpha(state.kick.current);

    const bool ready =
        open && state.kick.current >= 1.0F && state.kick.target >= 1.0F;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const play::room *room_ptr = core::active_play_room(game);

    if (room_ptr == nullptr) {
        return;
    }

    const play::room &room = *room_ptr;

    const auto listed = static_cast<std::size_t>(
        std::ranges::count_if(room.players, play_listed_player));

    const float rows_height = table_row_height * static_cast<float>(listed);

    const float fixed_height = dialog_content_top + table_gap +
                               table_row_height + modal_footer_gap +
                               engine::ui::theme::modal_footer_height +
                               dialog_padding + engine::ui::theme::stroke;

    const float max_height =
        static_cast<float>(frame.dp_height) - (play_modal_margin * 2.0F);

    const float list_height =
        std::min(rows_height, std::max(0.0F, max_height - fixed_height));

    const float height = fixed_height + list_height;

    /** The authored width is the ideal: a viewport narrower than it takes the
        panel's own measure, because an unclamped 640dp panel puts the Kick
        column of a phone held upright off screen. */
    const rect box =
        engine::ui::panel_box(frame, {
                                         .width = kick_modal_width,
                                         .height = height,
                                         .margin = play_modal_margin,
                                     });

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::adminKickPlayer),
        opacity);

    const float top = area.y + table_gap;

    const rect list_box{
        .x = area.x,
        .y = top + table_row_height,
        .w = area.w,
        .h = list_height,
    };

    const float content_width =
        engine::ui::widget_detail::scroll_content_width(list_box, rows_height);

    const std::string_view kick_label =
        engine::i18n::tr(engine::i18n::key::adminKickPlayer);

    const float kick_width =
        frame.text->measure(kick_label,
                            engine::ui::make_text_style(
                                kick_button_size, engine::ui::theme::body_text,
                                text_align::Left, 0.0F)) +
        ((kick_button_padding + engine::ui::theme::stroke) * 2.0F);

    /** The action column never shrinks under the button it holds: a narrow
        panel pays for it out of the text columns, which elide. */
    const float action_width = std::max(kick_width, content_width * 0.16F);

    const float text_width = content_width - action_width;

    const float player_width = text_width * 0.4286F;
    const float character_width = text_width * 0.3810F;
    const float ping_width = text_width - player_width - character_width;

    const std::array<float, 4> widths{
        player_width,
        character_width,
        ping_width,
        action_width,
    };

    const rect head{
        .x = area.x,
        .y = top,
        .w = content_width,
        .h = table_row_height,
    };

    const std::array<std::string_view, 4> labels{
        engine::i18n::tr(engine::i18n::key::columnPlayer),
        engine::i18n::tr(engine::i18n::key::columnCharacter),
        engine::i18n::tr(engine::i18n::key::columnPing),
        std::string_view{},
    };

    draw_table_head(frame, head,
                    {.labels = labels, .widths = widths, .left_count = 3},
                    opacity);

    text_style style = engine::ui::make_text_style(
        table_body_size, engine::ui::theme::body_text.scaled_alpha(opacity),
        text_align::Left, table_row_height);

    style.ellipsis = true;

    /** The offset is cleared by `reset_hidden_scrolls` in the panel pass, which
        waits for the fade to leave the screen instead of snapping a list the
        player is still watching back to its top. */
    const widget_id scroll_id = widget_key("play-kick-scroll");

    const float offset =
        listed > 0
            ? engine::ui::scroll_area(frame, scroll_id, list_box, rows_height)
            : 0.0F;

    float y = list_box.y - offset;

    for (const play::player &player : room.players) {
        if (!play_listed_player(player)) {
            continue;
        }

        const rect row{
            .x = area.x,
            .y = y,
            .w = content_width,
            .h = table_row_height,
        };

        frame.text->draw(
            *frame.draw, display_player_name(player),
            {.x = row.x, .y = row.y, .w = player_width, .h = row.h}, style);

        frame.text->draw(*frame.draw, display_character_name(player),
                         {
                             .x = row.x + player_width,
                             .y = row.y,
                             .w = character_width,
                             .h = row.h,
                         },
                         style);

        frame.text->draw(*frame.draw,
                         ping_text(player.info.ping, state.ping_text),
                         {
                             .x = row.x + player_width + character_width,
                             .y = row.y,
                             .w = ping_width,
                             .h = row.h,
                         },
                         style);

        button_style kick_style;
        kick_style.font_size = kick_button_size;
        kick_style.alpha = opacity;

        const rect kick_box{
            .x = row.x + content_width - kick_width,
            .y = row.y + ((table_row_height - kick_button_height) * 0.5F),
            .w = kick_width,
            .h = kick_button_height,
        };

        if (engine::ui::button(frame,
                               widget_key("play-kick-player", player.info.id),
                               kick_box, kick_label, kick_style) &&
            ready) {
            if (play::driver *driver = core::active_play_driver(game)) {
                driver->submit_kick(player.info.id);
            }
        }

        y += table_row_height;
    }

    if (listed > 0) {
        engine::ui::scroll_area_end(
            frame, scroll_id, list_box,
            {.content_height = rows_height, .offset = offset});
    }

    const rect footer{
        .x = area.x,
        .y = list_box.bottom() + modal_footer_gap,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    button_style close_style;
    close_style.alpha = opacity;

    if (engine::ui::button(frame, widget_key("play-kick-close"), footer,
                           engine::i18n::tr(engine::i18n::key::commonClose),
                           close_style) &&
        ready) {
        state.kick_modal_open = false;
    }
}
} // namespace manotete::game::ui
