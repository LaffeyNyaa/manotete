#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct play_server_panels_local {

    static void draw_server_thumb(core::game &game, frame &frame,
                                  const rect &box, float opacity);

    static void draw_server_summary(core::game &game, frame &frame,
                                    const rect &body, float opacity);

    static float draw_common_admin_buttons(frame &frame, play_view &state,
                                           const play::room &room,
                                           const rect &body,
                                           const admin_column_metrics &metrics);

    static void draw_optional_admin_buttons(frame &frame, play_view &state,
                                            const play::room &room,
                                            play::room_driver *driver,
                                            const rect &body,
                                            const admin_column_metrics &metrics,
                                            float next_y);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;
constexpr float server_thumb_size = 202.0F;
constexpr float server_info_gap = 20.0F;
constexpr float server_line_height = 44.0F;
constexpr float server_label_width = 76.0F;
constexpr float admin_button_height = 64.0F;
constexpr float admin_button_gap = 12.0F;
constexpr int admin_button_size = 20;

void play_server_panels_local::draw_server_thumb(core::game &game, frame &frame,
                                                 const rect &box,
                                                 float opacity) {
    const play::room &room = *game.active_play_room();

    const engine::gpu::texture_id texture =
        room.map.thumbnail.empty() ? engine::gpu::texture_none
                                   : game.assets()->texture(room.map.thumbnail);

    card_surface_helpers::draw_card_face(
        frame, card_geometry_for(box),
        {
            .tint = engine::ui::theme::control,
            .border = engine::ui::theme::border,
            .image = texture,
            .image_aspect = 0.0F,
            .fit = card_fit::Cover,
            .opacity = opacity,
        });

    if (texture == engine::gpu::texture_none) {
        screen_helpers::label(
            frame, box.inset(engine::ui::theme::stroke),
            engine::i18n::tr(engine::i18n::key::loadingTitle),
            static_cast<int>(engine::ui::theme::body_size),
            engine::ui::theme::secondary.scaled_alpha(opacity),
            text_align::Center);
    }
}

void play_server_panels_local::draw_server_summary(core::game &game,
                                                   frame &frame,
                                                   const rect &body,
                                                   float opacity) {
    const play::room &room = *game.active_play_room();

    const rect thumb{
        .x = body.x,
        .y = body.y,
        .w = server_thumb_size,
        .h = server_thumb_size,
    };

    play_server_panels_local::draw_server_thumb(game, frame, thumb, opacity);

    const float lines_height = server_line_height * 3.0F;
    const float info_x = thumb.right() + server_info_gap;
    const float info_width = body.right() - info_x;
    float y = body.y + ((server_thumb_size - lines_height) * 0.5F);

    const std::string players_text =
        format_room_count(static_cast<unsigned>(room.people_count()),
                          static_cast<unsigned>(room.capacity));

    struct line {
        std::string_view label;
        std::string_view text;
    };

    const std::array<line, 3> lines{
        line{.label = engine::i18n::key::roomName, .text = room.room_name},
        line{.label = engine::i18n::key::mapName, .text = room.map_name},
        line{
            .label = engine::i18n::key::labelPlayers,
            .text = players_text,
        },
    };

    for (const line &entry : lines) {
        screen_helpers::field_label(frame,
                                    {
                                        .x = info_x,
                                        .y = y,
                                        .w = server_label_width,
                                        .h = server_line_height,
                                    },
                                    engine::i18n::tr(entry.label), opacity);

        text_style value_style = engine::ui::make_text_style(
            static_cast<int>(engine::ui::theme::section_size),
            engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Left, server_line_height);

        value_style.face = engine::ui::font_face::Title;
        value_style.ellipsis = true;

        frame.surfaces().text().draw(frame.surfaces().draw(), entry.text,
                                     {
                                         .x = info_x + server_label_width,
                                         .y = y,
                                         .w = info_width - server_label_width,
                                         .h = server_line_height,
                                     },
                                     value_style);

        y += server_line_height;
    }
}
} // namespace

void play_view::draw_server_table(core::game &game, frame &frame,
                                  const rect &body, float opacity) {
    play_view &state = *this;
    const play::room &room = *game.active_play_room();
    const float top = body.y + server_thumb_size + table_gap;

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
    play_server_panels_local::draw_server_summary(game, frame, body, opacity);
    state.draw_server_table(game, frame, body, opacity);
}

/// The width, scroll offset and fade of the admin column, bundled so the
/// offsets cannot be exchanged at the call site.
/// Draws the admin column's entries: login, kick and broadcast, the script
/// and bots entries when the room offers them. The caller keeps the modal
/// guard and the scroll area around it.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param room Room state providing players, roles and history.
/// @param body Inner body rectangle in logical pixels.
/// @param metrics Read-only admin_column_metrics borrowed for the call.
/// @return Computed value in the units of the surrounding layout.

float play_server_panels_local::draw_common_admin_buttons(
    frame &frame, play_view &state, const play::room &room, const rect &body,
    const admin_column_metrics &metrics) {
    button_style style;
    style.font_size = admin_button_size;
    style.alpha = metrics.opacity;

    const rect login_box{
        .x = body.x,
        .y = body.y - metrics.offset,
        .w = metrics.column_width,
        .h = admin_button_height,
    };

    if (frame.buttons().button(widget_key("play-admin-login"), login_box,
                               engine::i18n::tr(engine::i18n::key::adminLogin),
                               style)) {
        state.admin_modal_open() = true;
    }

    button_style kick_style = style;
    kick_style.disabled = !room.admin_logged;

    const rect kick_box{
        .x = body.x,
        .y = login_box.bottom() + admin_button_gap,
        .w = metrics.column_width,
        .h = admin_button_height,
    };

    if (frame.buttons().button(
            widget_key("play-admin-kick"), kick_box,
            engine::i18n::tr(engine::i18n::key::adminKickPlayer), kick_style) &&
        room.admin_logged) {
        state.kick_modal_open() = true;
    }

    button_style broadcast_style = style;
    broadcast_style.disabled = !room.admin_logged;

    const rect broadcast_box{
        .x = body.x,
        .y = kick_box.bottom() + admin_button_gap,
        .w = metrics.column_width,
        .h = admin_button_height,
    };

    if (frame.buttons().button(
            widget_key("play-admin-broadcast"), broadcast_box,
            engine::i18n::tr(engine::i18n::key::adminBroadcast),
            broadcast_style) &&
        room.admin_logged) {
        state.broadcast_modal_open() = true;
    }

    button_style items_style = style;
    items_style.disabled = !room.admin_logged;

    const rect items_box{
        .x = body.x,
        .y = broadcast_box.bottom() + admin_button_gap,
        .w = metrics.column_width,
        .h = admin_button_height,
    };

    if (frame.buttons().button(
            widget_key("play-admin-items"), items_box,
            engine::i18n::tr(engine::i18n::key::itemsAdminTitle),
            items_style) &&
        room.admin_logged) {
        state.items_admin().items_open = true;
    }

    return items_box.bottom() + admin_button_gap;
}

void play_server_panels_local::draw_optional_admin_buttons(
    frame &frame, play_view &state, const play::room &room,
    play::room_driver *driver, const rect &body,
    const admin_column_metrics &metrics, float next_y) {
    button_style style;
    style.font_size = admin_button_size;
    style.alpha = metrics.opacity;

    if (driver != nullptr && driver->script_available()) {
        button_style script_style = style;
        script_style.disabled = !room.admin_logged;

        const rect script_box{
            .x = body.x,
            .y = next_y,
            .w = metrics.column_width,
            .h = admin_button_height,
        };

        if (frame.buttons().button(
                widget_key("play-admin-script"), script_box,
                engine::i18n::tr(engine::i18n::key::playScriptTitle),
                script_style) &&
            room.admin_logged) {
            state.script_open() = true;
        }

        next_y = script_box.bottom() + admin_button_gap;
    }

    if (driver != nullptr && driver->bots_available()) {
        button_style bots_style = style;
        bots_style.disabled = !room.admin_logged;

        const rect bots_box{
            .x = body.x,
            .y = next_y,
            .w = metrics.column_width,
            .h = admin_button_height,
        };

        if (frame.buttons().button(
                widget_key("play-admin-bots"), bots_box,
                engine::i18n::tr(engine::i18n::key::botsTitle), bots_style) &&
            room.admin_logged) {
            state.bots_open() = true;
            driver->request_bot_list();
        }
    }
}

void play_view::draw_admin_entries(frame &frame, const play::room &room,
                                   play::room_driver *driver, const rect &body,
                                   const admin_column_metrics &metrics) {
    play_view &state = *this;

    const float next_y = play_server_panels_local::draw_common_admin_buttons(
        frame, state, room, body, metrics);

    play_server_panels_local::draw_optional_admin_buttons(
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
