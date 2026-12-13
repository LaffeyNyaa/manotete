#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::button_style;
using engine::ui::corners;
using engine::ui::text_align;
using engine::ui::text_style;

constexpr float table_gap = 16.0f;
constexpr float table_row_height = 30.0f;
constexpr int table_head_size = 16;
constexpr int table_body_size = 18;

constexpr float server_thumb_size = 202.0f;
constexpr float server_info_gap = 20.0f;
constexpr float server_line_height = 44.0f;
constexpr float server_label_width = 76.0f;

constexpr float admin_button_height = 64.0f;
constexpr float admin_button_gap = 12.0f;
constexpr float admin_status_gap = 8.0f;
constexpr float admin_status_height = 26.0f;
constexpr int admin_button_size = 20;

constexpr float login_modal_width = 460.0f;
constexpr float login_modal_height = 184.0f;
constexpr float modal_footer_gap = 16.0f;
constexpr float kick_modal_width = 640.0f;

constexpr float kick_scrollbar_width =
    engine::ui::widget_detail::scrollbar_width;

constexpr float kick_button_padding = 10.0f;
constexpr int kick_button_size = 14;
constexpr float kick_button_height = 26.0f;

constexpr float broadcast_modal_width = 460.0f;
constexpr float broadcast_modal_height = 184.0f;

std::string_view ping_text(std::uint32_t ping, std::array<char, 32> &buffer) {
    const std::string format{engine::i18n::tr(engine::i18n::key::pingValue)};

    SDL_snprintf(buffer.data(), buffer.size(), format.c_str(),
                 static_cast<int>(ping));

    return buffer.data();
}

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

    std::array<char, 32> players_text{};

    SDL_snprintf(players_text.data(), players_text.size(), "%u/%u",
                 static_cast<unsigned>(room.people_count()),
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
            .text = players_text.data(),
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

/** One table's columns and how many of them sit left-aligned; bundled because a
    count next to the width span can silently trade places with it. */
struct table_columns {
    std::span<const std::string_view> labels;
    std::span<const float> widths;
    int left_count = 0;
};

void draw_table_head(frame_state &frame, const rect &row,
                     const table_columns &columns, float opacity = 1.0f) {
    float x = row.x;

    for (std::size_t index = 0; index < columns.labels.size(); ++index) {
        const rect cell{
            .x = x,
            .y = row.y,
            .w = columns.widths[index],
            .h = row.h,
        };

        const bool right = std::cmp_greater_equal(index, columns.left_count);

        label(frame, cell, columns.labels[index], table_head_size,
              engine::ui::theme::secondary.scaled_alpha(opacity),
              right ? text_align::Right : text_align::Left);

        x += columns.widths[index];
    }
}

void draw_server_table(core::state &game, frame_state &frame, play_state &state,
                       const rect &body, float opacity) {
    const play::room &room = *core::active_play_room(game);
    const float top = body.y + server_thumb_size + table_gap;
    const float player_width = body.w * 0.4f;
    const float character_width = body.w * 0.4f;
    const float ping_width = body.w * 0.2f;

    const std::array<float, 3> widths{
        player_width,
        character_width,
        ping_width,
    };

    const rect head{.x = body.x, .y = top, .w = body.w, .h = table_row_height};

    const std::array<std::string_view, 3> labels{
        engine::i18n::tr(engine::i18n::key::columnPlayer),
        engine::i18n::tr(engine::i18n::key::columnCharacter),
        engine::i18n::tr(engine::i18n::key::columnPing),
    };

    draw_table_head(frame, head,
                    {.labels = labels, .widths = widths, .left_count = 3},
                    opacity);

    float y = top + table_row_height;

    for (const play::player &player : room.players) {
        if (!play_listed_player(player)) {
            continue;
        }

        const rect row{.x = body.x, .y = y, .w = body.w, .h = table_row_height};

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
}
} // namespace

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

    const rect login_box{
        .x = body.x,
        .y = body.y,
        .w = body.w,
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
        .w = body.w,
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
        .w = body.w,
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
    if (driver != nullptr && driver->script_available()) {
        button_style script_style = style;
        script_style.disabled = !room.admin_logged;

        const rect script_box{
            .x = body.x,
            .y = next_y,
            .w = body.w,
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
    if (driver != nullptr && driver->bots_available()) {
        button_style bots_style = style;
        bots_style.disabled = !room.admin_logged;

        const rect bots_box{
            .x = body.x,
            .y = next_y,
            .w = body.w,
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
        label(
            frame,
            {.x = body.x, .y = status_y, .w = body.w, .h = admin_status_height},
            engine::i18n::tr(engine::i18n::key::admin),
            static_cast<int>(engine::ui::theme::body_size),
            engine::ui::theme::secondary.scaled_alpha(opacity),
            text_align::Left);
    }
}

void draw_login_modal(core::state &game, frame_state &frame, play_state &state,
                      bool open, bool focus_input) {
    const float opacity = engine::ui::modal_alpha(state.admin_login.current);

    const bool ready = open && state.admin_login.current >= 1.0f &&
                       state.admin_login.target >= 1.0f;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const rect box{
        .x = (static_cast<float>(frame.dp_width) - login_modal_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - login_modal_height) * 0.5f,
        .w = login_modal_width,
        .h = login_modal_height,
    };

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

    const bool ready = open && state.broadcast.current >= 1.0f &&
                       state.broadcast.target >= 1.0f;

    const engine::ui::modal_scope guard{frame, opacity, !ready};

    const rect box{
        .x =
            (static_cast<float>(frame.dp_width) - broadcast_modal_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - broadcast_modal_height) *
             0.5f,
        .w = broadcast_modal_width,
        .h = broadcast_modal_height,
    };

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
        open && state.kick.current >= 1.0f && state.kick.target >= 1.0f;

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
        static_cast<float>(frame.dp_height) - (page_padding_y * 2.0f);

    const float list_height =
        std::min(rows_height, std::max(0.0f, max_height - fixed_height));

    const float height = fixed_height + list_height;

    const rect box{
        .x = (static_cast<float>(frame.dp_width) - kick_modal_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - height) * 0.5f,
        .w = kick_modal_width,
        .h = height,
    };

    const rect area = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::adminKickPlayer),
        opacity);

    const float content_width =
        rows_height > list_height ? area.w - kick_scrollbar_width : area.w;

    const float player_width = content_width * 0.36f;
    const float character_width = content_width * 0.32f;
    const float ping_width = content_width * 0.16f;

    const float action_width =
        content_width - player_width - character_width - ping_width;

    const std::array<float, 4> widths{
        player_width,
        character_width,
        ping_width,
        action_width,
    };

    const float top = area.y + table_gap;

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

    const std::string_view kick_label =
        engine::i18n::tr(engine::i18n::key::adminKickPlayer);

    const float kick_width =
        frame.text->measure(kick_label,
                            engine::ui::make_text_style(
                                kick_button_size, engine::ui::theme::body_text,
                                text_align::Left, 0.0f)) +
        ((kick_button_padding + engine::ui::theme::stroke) * 2.0f);

    if (!open) {
        engine::ui::widget_state &scroll =
            frame.state(widget_key("play-kick-scroll"));

        scroll.scroll = 0.0f;
        scroll.scroll_shown = 0.0f;
    }

    const rect list_box{
        .x = area.x,
        .y = top + table_row_height,
        .w = content_width,
        .h = list_height,
    };

    const float offset =
        listed > 0
            ? engine::ui::scroll_area(frame, widget_key("play-kick-scroll"),
                                      list_box, rows_height)
            : 0.0f;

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
            .y = row.y + ((table_row_height - kick_button_height) * 0.5f),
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
            frame, widget_key("play-kick-scroll"), list_box,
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
