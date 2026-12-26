#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/server_panel.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using detail::admin_button_gap;
using detail::admin_button_height;
} // namespace

void play_view::draw_server_table(core::game &game, frame &frame,
                                  const rect &body, float opacity) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    const float top = body.y + detail::server_thumb_size + table_gap;

    const int listed = static_cast<int>(
        std::ranges::count_if(room.players, [](const play::player &player) {
            return play_listed_player(player);
        }));

    // The rows scroll under the header, which stays put: a table whose column
    // names slide away reads as a list of unrelated lines, and a room with
    // more players than the panel holds must still be readable to its last.
    const rect rows{
        .x = body.x,
        .y = top + table_row_height,
        .w = body.w,
        .h = std::max(0.0F, body.bottom() - (top + table_row_height)),
    };

    const float content_height = table_row_height * static_cast<float>(listed);

    const widget_id scroll_id = widget_key("play-server-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, rows, content_height);

    // The band the bar owns comes off the columns only when the table really
    // scrolls, so a short list keeps its full width.
    const float row_width =
        engine::ui::widget_detail::scroll_content_width(rows, content_height);

    const std::array<float, 4> widths =
        player_table_columns({.row = row_width});

    const rect head{
        .x = body.x,
        .y = top,
        .w = row_width,
        .h = table_row_height,
    };

    const std::array<std::string_view, 3> labels{
        engine::i18n::tr(engine::i18n::key::columnPlayer),
        engine::i18n::tr(engine::i18n::key::columnCharacter),
        engine::i18n::tr(engine::i18n::key::columnPing),
    };

    play_player_table_helpers::draw_table_head(
        frame, head,
        {
            .labels = labels,
            .widths = std::span<const float>(widths.data(), 3),
            .left_count = 3,
        },
        opacity);

    float y = rows.y - offset;

    for (const play::player &player : room.players) {
        if (!play_listed_player(player)) {
            continue;
        }

        const rect row{
            .x = body.x,
            .y = y,
            .w = row_width,
            .h = table_row_height,
        };

        play_player_table_helpers::draw_player_row(
            frame, row, widths,
            {
                .player = display_player_name(player),
                .character = display_character_name(player),
                .ping = ui::ping_text(player.info.ping, state.ping_text()),
            },
            opacity);

        y += table_row_height;
    }

    frame.scrolling().scroll_area_end(
        scroll_id, rows, {.content_height = content_height, .offset = offset},
        opacity);
}

void play_view::draw_server(core::game &game, frame &frame, float opacity) {
    play_view &state = *this;
    const rect body = overlay_body(frame);
    detail::server_panel::draw_server_summary(game, frame, body, opacity);
    state.draw_server_table(game, frame, body, opacity);
}

void play_view::draw_admin_entries(frame &frame, const play::room &room,
                                   play::room_driver *driver, const rect &body,
                                   const admin_column_metrics &metrics) {
    play_view &state = *this;

    const float next_y = detail::server_panel::draw_common_admin_buttons(
        frame, state, room, body, metrics);

    detail::server_panel::draw_optional_admin_buttons(
        frame, state, room, driver, body, metrics, next_y);
}

void play_view::draw_admin(core::game &game, frame &frame, float opacity) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    play::room_driver *driver = game.session_driver();
    const rect body = overlay_body(frame);

    // The fading login, kick, broadcast and bots windows draw above this
    // panel, so the panel must stay quiet while any of them is still visible.
    std::optional<input_block> modal_guard;

    if (state.admin_login().visible() || state.kick().visible() ||
        state.broadcast().visible() || state.bots().visible() ||
        state.bots_add().visible() || state.script().visible() ||
        state.items_admin().items.visible()) {
        modal_guard.emplace(frame);
    }

    // The column's height is known before its buttons are placed, because a
    // short window scrolls it instead of cutting its last entry off.
    const bool script_entry = driver != nullptr && driver->script_available();
    const bool bots_entry = driver != nullptr && driver->bots_available();

    const float entry_count =
        4.0F + (script_entry ? 1.0F : 0.0F) + (bots_entry ? 1.0F : 0.0F);

    const float content_height = (entry_count * admin_button_height) +
                                 ((entry_count - 1.0F) * admin_button_gap);

    const widget_id scroll_id = widget_key("play-admin-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, body, content_height);

    // The column fills the panel, the admin panel's one width exception,
    // minus only the band a scrolling column reserves for its bar.
    const float column_width =
        engine::ui::widget_detail::scroll_content_width(body, content_height);

    state.draw_admin_entries(
        frame, room, driver, body,
        {.column_width = column_width, .offset = offset, .opacity = opacity});

    frame.scrolling().scroll_area_end(
        scroll_id, body, {.content_height = content_height, .offset = offset},
        opacity);
}
} // namespace manotete::game::ui
