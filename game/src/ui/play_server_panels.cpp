#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/play_player_table.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr int table_head_size = 16;

constexpr float server_thumb_size = 202.0f;
constexpr float server_info_gap = 20.0f;
constexpr float server_line_height = 44.0f;
constexpr float server_label_width = 76.0f;

constexpr float admin_button_height = 64.0f;
constexpr float admin_button_gap = 12.0f;
constexpr float admin_status_gap = 8.0f;
constexpr float admin_status_height = 26.0f;
constexpr int admin_button_size = 20;

void draw_server_thumb(core::state &game, frame_state &frame, const rect &box,
                       float opacity) {
    const play::room &room = *core::active_play_room(game);

    const corners radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius);

    frame.draw->fill_rounded(
        box, engine::ui::theme::control.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, engine::ui::theme::border.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);

    const rect content{
        .x = box.x + engine::ui::theme::stroke,
        .y = box.y + engine::ui::theme::stroke,
        .w = box.w - (engine::ui::theme::stroke * 2.0f),
        .h = box.h - (engine::ui::theme::stroke * 2.0f),
    };

    const engine::gpu::texture_id texture =
        room.map.thumbnail.empty() ? engine::gpu::texture_none
                                   : game.assets->texture(room.map.thumbnail);

    if (texture == engine::gpu::texture_none) {
        label(frame, content, engine::i18n::tr(engine::i18n::key::loadingTitle),
              static_cast<int>(engine::ui::theme::body_size),
              engine::ui::theme::secondary.scaled_alpha(opacity),
              text_align::Center);

        return;
    }

    engine::ui::image_style style;

    style.radius =
        engine::ui::uniform_corners(engine::ui::theme::card_radius - 1.0f);

    style.tint =
        engine::ui::color{.r = 255, .g = 255, .b = 255, .a = 255}.scaled_alpha(
            opacity);

    frame.draw->image(texture, content, style, 0.0f);
}

void draw_server_summary(core::state &game, frame_state &frame,
                         const rect &body, float opacity) {
    const play::room &room = *core::active_play_room(game);

    const rect thumb{
        .x = body.x,
        .y = body.y,
        .w = server_thumb_size,
        .h = server_thumb_size,
    };

    draw_server_thumb(game, frame, thumb, opacity);

    const float lines_height = server_line_height * 3.0f;
    const float info_x = thumb.right() + server_info_gap;
    const float info_width = body.right() - info_x;
    float y = body.y + ((server_thumb_size - lines_height) * 0.5f);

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
        field_label(frame,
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

        frame.text->draw(*frame.draw, entry.text,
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

void draw_server_table(core::state &game, frame_state &frame, play_state &state,
                       const rect &body, float opacity) {
    const play::room &room = *core::active_play_room(game);
    const float top = body.y + server_thumb_size + table_gap;

    const int listed = static_cast<int>(
        std::ranges::count_if(room.players, [](const play::player &player) {
            return play_listed_player(player);
        }));

    /** The rows scroll under the header, which stays put: a table whose column
        names slide away reads as a list of unrelated lines, and a room with
        more players than the panel holds must still be readable to its last. */
    const rect rows{
        .x = body.x,
        .y = top + table_row_height,
        .w = body.w,
        .h = std::max(0.0f, body.bottom() - (top + table_row_height)),
    };

    const float content_height = table_row_height * static_cast<float>(listed);

    const widget_id scroll_id = widget_key("play-server-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, rows, content_height);

    /** The band the bar owns comes off the columns only when the table really
        scrolls, so a short list keeps its full width. */
    const float row_width =
        engine::ui::widget_detail::scroll_content_width(rows, content_height);

    const float player_width = row_width * 0.4f;
    const float character_width = row_width * 0.4f;
    const float ping_width = row_width * 0.2f;

    const std::array<float, 3> widths{
        player_width,
        character_width,
        ping_width,
    };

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

    draw_table_head(frame, head,
                    {.labels = labels, .widths = widths, .left_count = 3},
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

        text_style style = engine::ui::make_text_style(
            table_body_size, engine::ui::theme::body_text.scaled_alpha(opacity),
            text_align::Left, table_row_height);

        style.ellipsis = true;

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

        y += table_row_height;
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, rows,
        {.content_height = content_height, .offset = offset}, opacity);
}
} // namespace

std::string_view ping_text(std::uint32_t ping, std::string &buffer) {
    buffer = engine::i18n::format(engine::i18n::key::pingValue,
                                  static_cast<int>(ping));

    return buffer;
}

void draw_table_head(frame_state &frame, const rect &row,
                     const table_columns &columns, float opacity) {
    float x = row.x;

    for (std::size_t index = 0; index < columns.labels.size(); ++index) {
        const float width = columns.widths.subspan(index, 1).front();

        const rect cell{
            .x = x,
            .y = row.y,
            .w = width,
            .h = row.h,
        };

        const bool right = std::cmp_greater_equal(index, columns.left_count);

        label(frame, cell, columns.labels.subspan(index, 1).front(),
              table_head_size,
              engine::ui::theme::secondary.scaled_alpha(opacity),
              right ? text_align::Right : text_align::Left);

        x += width;
    }
}

void draw_server(core::state &game, frame_state &frame, play_state &state,
                 float opacity) {
    const rect body = overlay_body(frame);
    draw_server_summary(game, frame, body, opacity);
    draw_server_table(game, frame, state, body, opacity);
}

void draw_admin(core::state &game, frame_state &frame, play_state &state,
                float opacity) {
    const play::room &room = *core::active_play_room(game);
    play::driver *driver = core::active_play_driver(game);
    const rect body = overlay_body(frame);

    // The fading login, kick, broadcast and bots windows draw above this
    // panel, so the panel must stay quiet while any of them is still visible.
    std::optional<input_block> modal_guard;

    if (state.admin_login.current > 0.0f || state.kick.current > 0.0f ||
        state.broadcast.current > 0.0f || state.bots.current > 0.0f ||
        state.bots_add.current > 0.0f || state.script.current > 0.0f) {
        modal_guard.emplace(frame);
    }

    const std::string_view login =
        engine::i18n::tr(engine::i18n::key::adminLogin);

    const std::string_view kick =
        engine::i18n::tr(engine::i18n::key::adminKickPlayer);

    button_style style;
    style.font_size = admin_button_size;
    style.alpha = opacity;

    /** The column's height is known before its buttons are placed, because a
        short window scrolls it instead of cutting its last entry off. */
    const bool script_entry = driver != nullptr && driver->script_available();

    const bool bots_entry = driver != nullptr && driver->bots_available();

    const float entry_count =
        3.0f + (script_entry ? 1.0f : 0.0f) + (bots_entry ? 1.0f : 0.0f);

    const float status_height =
        room.admin_logged ? admin_status_height + admin_status_gap : 0.0f;

    const float content_height = (entry_count * admin_button_height) +
                                 ((entry_count - 1.0f) * admin_button_gap) +
                                 admin_status_gap + status_height;

    const widget_id scroll_id = widget_key("play-admin-scroll");

    const float offset =
        engine::ui::scroll_area(frame, scroll_id, body, content_height);

    /** The column fills the panel, the admin panel's one width exception,
        minus only the band a scrolling column reserves for its bar. */
    const float column_width =
        engine::ui::widget_detail::scroll_content_width(body, content_height);

    const rect login_box{
        .x = body.x,
        .y = body.y - offset,
        .w = column_width,
        .h = admin_button_height,
    };

    if (engine::ui::button(frame, widget_key("play-admin-login"), login_box,
                           login, style)) {
        state.admin_modal_open = true;
    }

    button_style kick_style = style;
    kick_style.disabled = !room.admin_logged;

    const rect kick_box{
        .x = body.x,
        .y = body.y + admin_button_height + admin_button_gap,
        .w = column_width,
        .h = admin_button_height,
    };

    if (engine::ui::button(frame, widget_key("play-admin-kick"), kick_box, kick,
                           kick_style) &&
        room.admin_logged) {
        state.kick_modal_open = true;
    }

    const rect broadcast_box{
        .x = body.x,
        .y = kick_box.bottom() + admin_button_gap,
        .w = column_width,
        .h = admin_button_height,
    };

    button_style broadcast_style = style;
    broadcast_style.disabled = !room.admin_logged;

    if (engine::ui::button(frame, widget_key("play-admin-broadcast"),
                           broadcast_box,
                           engine::i18n::tr(engine::i18n::key::adminBroadcast),
                           broadcast_style) &&
        room.admin_logged) {
        state.broadcast_modal_open = true;
    }

    float status_y = broadcast_box.bottom() + admin_status_gap;

    float next_y = broadcast_box.bottom() + admin_button_gap;

    /** Only the host's own machine reads the script library, so the play-script
        entry joins the admin column only there. */
    if (script_entry) {
        button_style script_style = style;
        script_style.disabled = !room.admin_logged;

        const rect script_box{
            .x = body.x,
            .y = next_y,
            .w = column_width,
            .h = admin_button_height,
        };

        if (engine::ui::button(
                frame, widget_key("play-admin-script"), script_box,
                engine::i18n::tr(engine::i18n::key::playScriptTitle),
                script_style) &&
            room.admin_logged) {
            state.script_open = true;
        }

        status_y = script_box.bottom() + admin_status_gap;
        next_y = script_box.bottom() + admin_button_gap;
    }

    /** The room offers computer players only when it was created with them
        allowed, so the button joins the admin entries only then; like the kick
        entry it answers once an admin is logged in. */
    if (bots_entry) {
        button_style bots_style = style;
        bots_style.disabled = !room.admin_logged;

        const rect bots_box{
            .x = body.x,
            .y = next_y,
            .w = column_width,
            .h = admin_button_height,
        };

        if (engine::ui::button(frame, widget_key("play-admin-bots"), bots_box,
                               engine::i18n::tr(engine::i18n::key::botsTitle),
                               bots_style) &&
            room.admin_logged) {
            state.bots_open = true;
            driver->request_bot_list();
        }

        status_y = bots_box.bottom() + admin_status_gap;
    }

    if (room.admin_logged) {
        label(frame,
              {
                  .x = body.x,
                  .y = status_y,
                  .w = column_width,
                  .h = admin_status_height,
              },
              engine::i18n::tr(engine::i18n::key::admin),
              static_cast<int>(engine::ui::theme::body_size),
              engine::ui::theme::secondary.scaled_alpha(opacity),
              text_align::Left);
    }

    engine::ui::scroll_area_end(
        frame, scroll_id, body,
        {.content_height = content_height, .offset = offset}, opacity);
}
} // namespace manotete::game::ui
