#include "manotete/game/ui/server_panel.h"

#include <array>
#include <string>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::button_style;
using engine::ui::text_align;
using engine::ui::text_style;
} // namespace

void server_panel::draw_server_thumb(core::game &game, frame &frame,
                                     const rect &box, float opacity) {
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

void server_panel::draw_server_summary(core::game &game, frame &frame,
                                       const rect &body, float opacity) {
    const play::room &room = *game.active_play_room();

    const rect thumb{
        .x = body.x,
        .y = body.y,
        .w = server_thumb_size,
        .h = server_thumb_size,
    };

    draw_server_thumb(game, frame, thumb, opacity);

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

float server_panel::draw_common_admin_buttons(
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

void server_panel::draw_optional_admin_buttons(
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
} // namespace manotete::game::ui::detail
