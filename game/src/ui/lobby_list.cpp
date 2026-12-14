#include "manotete/game/ui/lobby_list.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
namespace theme = engine::ui::theme;

constexpr float panel_gap = 12.0f;
constexpr float panel_padding = 16.0f;
constexpr float toolbar_height = 40.0f;
constexpr float toolbar_gap = 12.0f;
constexpr float action_gap = 8.0f;
constexpr float row_height = 56.0f;
constexpr float row_gap = 6.0f;
constexpr float row_padding = 13.0f;
constexpr float row_padding_y = 8.0f;
constexpr float name_height = 22.0f;
constexpr float detail_gap = 2.0f;
constexpr float detail_height = 18.0f;
constexpr float latency_width = 130.0f;
constexpr float players_width = 72.0f;
constexpr float column_gap = 8.0f;
constexpr float empty_line = 30.0f;
constexpr float message_line = 22.0f;
constexpr float message_gap = 10.0f;
constexpr float double_click_window = 0.35f;

std::string unknown_value() {
    return std::string(engine::i18n::tr(engine::i18n::key::serverValueUnknown));
}

std::string entry_label(const core::state &game, std::size_t index,
                        const net::server_probe_status &status) {
    if (!status.name.empty()) {
        return status.name;
    }

    return net::server_default_name(game, index);
}

std::string players_text(const net::server_probe_status &status) {
    if (status.reach != net::server_reach::Online) {
        return unknown_value();
    }

    return format_room_count(status.players, status.capacity);
}

std::string latency_text(const net::server_probe_status &status) {
    switch (status.reach) {
    case net::server_reach::Online:
        return engine::i18n::format(engine::i18n::key::pingValue,
                                    static_cast<int>(status.latency_ms));

    case net::server_reach::Incompatible:
        return std::string(
            engine::i18n::tr(status.protocol_mismatch
                                 ? engine::i18n::key::netVersionMismatch
                                 : engine::i18n::key::netGameVersionMismatch));

    default:
        return unknown_value();
    }
}

/** The four texts of one server row; bundled because four adjacent string views
    can silently be passed in the wrong slots. */
struct server_row_labels {
    std::string_view name;
    std::string_view address;
    std::string_view players;
    std::string_view latency;
};

bool row_pressed(frame_state &frame, widget_id id, const rect &box,
                 const server_row_labels &labels, bool selected,
                 bool incompatible, float opacity) {
    const std::string_view name = labels.name;
    const std::string_view address = labels.address;
    const std::string_view players = labels.players;
    const std::string_view latency = labels.latency;
    engine::ui::widget_state &state = frame.state(id);
    const bool pressed = engine::ui::pressable(frame, id, box, state, true);

    engine::ui::color face = theme::control;

    if (selected) {
        face = theme::control_hover;
    } else {
        face =
            engine::ui::mix(theme::control, theme::control_hover, state.hover);
    }

    face = engine::ui::mix(face, theme::control_press, state.press);

    const engine::ui::color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, state.hover);

    const engine::ui::corners radius =
        engine::ui::uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);
    frame.draw->stroke(box, line.scaled_alpha(opacity), radius, theme::stroke);

    const float right_edge = box.right() - row_padding;

    const float players_column =
        std::min(players_width, std::max(54.0f, box.w * 0.2f));

    const float latency_column =
        std::min(latency_width, std::max(90.0f, box.w * 0.32f));

    const float text_width =
        std::max(48.0f, right_edge - latency_column - players_column -
                            (column_gap * 2.0f) - (box.x + row_padding));

    const rect name_box{
        .x = box.x + row_padding,
        .y = box.y + row_padding_y,
        .w = text_width,
        .h = name_height,
    };

    const rect detail_box{
        .x = name_box.x,
        .y = name_box.bottom() + detail_gap,
        .w = text_width,
        .h = detail_height,
    };

    const rect latency_box{
        .x = right_edge - latency_column,
        .y = name_box.y,
        .w = latency_column,
        .h = name_height,
    };

    const rect players_box{
        .x = right_edge - latency_column - column_gap - players_column,
        .y = detail_box.y,
        .w = players_column,
        .h = detail_height,
    };

    const engine::ui::text_style name_style = engine::ui::make_text_style(
        theme::body_size, theme::body_text.scaled_alpha(opacity),
        text_align::Left, name_height);

    const engine::ui::text_style detail_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, detail_height);

    const engine::ui::text_style latency_style = engine::ui::make_text_style(
        theme::small_size,
        (incompatible ? theme::error : theme::secondary).scaled_alpha(opacity),
        text_align::Right, name_height);

    const engine::ui::text_style players_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Right, detail_height);

    std::string elided;

    frame.text->elide(name, name_style, name_box.w, elided);
    frame.text->draw(*frame.draw, elided, name_box, name_style);

    frame.text->elide(address, detail_style, detail_box.w, elided);
    frame.text->draw(*frame.draw, elided, detail_box, detail_style);

    frame.text->elide(latency, latency_style, latency_box.w, elided);
    frame.text->draw(*frame.draw, elided, latency_box, latency_style);

    frame.text->elide(players, players_style, players_box.w, elided);
    frame.text->draw(*frame.draw, elided, players_box, players_style);

    return pressed;
}

void open_add_dialog(join_state &view) {
    view.add_address.clear();
    view.add_error.clear();
    view.add_focus = true;
    view.add_modal.target = 1.0f;
}

void open_delete_dialog(core::state &game, join_state &view) {
    const std::vector<core::lobby_server> &servers =
        game.settings.lobby_servers;

    if (view.selected >= servers.size()) {
        return;
    }

    const core::lobby_server &entry = servers.at(view.selected);

    const std::string label = entry_label(
        game, view.selected, net::probe_status(game, entry.address));

    view.delete_index = view.selected;

    view.delete_text =
        engine::i18n::format(engine::i18n::key::dialogDeleteServer, label);

    view.delete_modal.target = 1.0f;
}

void join_selected(core::state &game, join_state &view) {
    const std::vector<core::lobby_server> &servers =
        game.settings.lobby_servers;

    if (view.selected >= servers.size()) {
        return;
    }

    const core::lobby_server &entry = servers.at(view.selected);

    if (net::probe_status(game, entry.address).reach ==
        net::server_reach::Incompatible) {
        return;
    }

    store_text(game.lobby.join_address, entry.address);

    if (!net::start_join(game)) {
        net::refresh_saved_servers(game);
    }
}

void draw_toolbar(core::state &game, const rect &area, float opacity,
                  bool interactive) {
    frame_state &frame = game.ui->frame();
    join_state &view = *game.join_view;

    const float top = area.bottom() - toolbar_height;
    const bool empty = game.settings.lobby_servers.empty();

    float x = area.x;

    auto draw_action = [&](widget_id id, std::string_view label, bool primary,
                           bool danger, bool disabled) {
        const float width =
            button_width(frame, label, {.size = theme::body_size});

        const rect box{.x = x, .y = top, .w = width, .h = toolbar_height};

        engine::ui::button_style style;
        style.primary = primary;
        style.danger = danger;
        style.disabled = disabled || !interactive;
        style.alpha = opacity;

        const bool pressed = engine::ui::button(frame, id, box, label, style);

        x += width + action_gap;

        return pressed;
    };

    if (draw_action(widget_key("join-add"),
                    engine::i18n::tr(engine::i18n::key::commonAdd), false,
                    false, false)) {
        game.lobby.message.at(0) = '\0';
        open_add_dialog(view);
    }

    if (draw_action(widget_key("join-refresh"),
                    engine::i18n::tr(engine::i18n::key::commonRefresh), false,
                    false, empty)) {
        game.lobby.message.at(0) = '\0';
        net::refresh_saved_servers(game);
    }

    if (draw_action(widget_key("join-delete"),
                    engine::i18n::tr(engine::i18n::key::commonDelete), false,
                    true, empty)) {
        game.lobby.message.at(0) = '\0';
        open_delete_dialog(game, view);
    }

    const std::string_view join_label =
        engine::i18n::tr(engine::i18n::key::serverJoin);

    const float join_width =
        button_width(frame, join_label, {.size = theme::body_size});

    const bool incompatible =
        !empty &&
        net::probe_status(game,
                          game.settings.lobby_servers.at(view.selected).address)
                .reach == net::server_reach::Incompatible;

    x = area.right() - join_width;

    if (draw_action(widget_key("join-connect"), join_label, true, false,
                    empty || incompatible)) {
        join_selected(game, view);
    }
}
} // namespace

void draw_server_list(core::state &game, float opacity, bool interactive) {
    frame_state &frame = game.ui->frame();
    join_state &view = *game.join_view;

    const rect area = page_area(frame);
    const float toolbar_space = toolbar_height + toolbar_gap;

    rect panel = page_body(frame, panel_gap);
    panel.h -= toolbar_space;

    const engine::ui::corners radius =
        engine::ui::uniform_corners(theme::panel_radius);

    frame.draw->fill_rounded(panel, theme::panel.scaled_alpha(opacity), radius);

    frame.draw->stroke(panel, theme::border.scaled_alpha(opacity), radius,
                       theme::stroke);

    const rect content = panel.inset(panel_padding);

    const std::vector<core::lobby_server> &servers =
        game.settings.lobby_servers;

    rect list_area = content;

    if (game.lobby.message.at(0) != '\0') {
        label_elided(
            frame,
            {.x = content.x, .y = content.y, .w = content.w, .h = message_line},
            game.lobby.message.data(), theme::body_size,
            theme::error.scaled_alpha(opacity));

        list_area.y += message_line + message_gap;
        list_area.h -= message_line + message_gap;
    }

    if (servers.empty()) {
        label(frame,
              {
                  .x = list_area.x,
                  .y = list_area.y,
                  .w = list_area.w,
                  .h = empty_line,
              },
              engine::i18n::tr(engine::i18n::key::serverListEmpty),
              theme::body_size, theme::secondary.scaled_alpha(opacity));
    } else {
        if (view.selected >= servers.size()) {
            view.selected = servers.size() - 1;
        }

        const std::vector<std::size_t> order = net::server_display_order(game);
        const float step = row_height + row_gap;

        const float list_height =
            (static_cast<float>(order.size()) * step) - row_gap;

        const float offset = engine::ui::scroll_area(
            frame, widget_key("join-server-scroll"), list_area, list_height);

        const rect viewport = list_area;

        // A visible bar owns the strip at the view's right edge, so rows stop
        // short of it instead of painting under the thumb.
        const float row_width = engine::ui::widget_detail::scroll_content_width(
            list_area, list_height);

        for (std::size_t position = 0; position < order.size(); ++position) {
            const std::size_t index = order.at(position);

            const rect row{
                .x = list_area.x,
                .y = list_area.y + 1.0f - offset +
                     (static_cast<float>(position) * step),
                .w = row_width,
                .h = row_height,
            };

            if (row.bottom() < viewport.y || row.y > viewport.bottom()) {
                continue;
            }

            const core::lobby_server &entry = servers.at(index);

            const net::server_probe_status &status =
                net::probe_status(game, entry.address);

            const bool pressed = row_pressed(
                frame, widget_key("join-server", index), row,
                {
                    .name = entry_label(game, index, status),
                    .address = entry.address,
                    .players = players_text(status),
                    .latency = latency_text(status),
                },
                view.selected == index,
                status.reach == net::server_reach::Incompatible, opacity);

            if (!pressed || !interactive) {
                continue;
            }

            if (view.click_timer > 0.0f && view.click_index == index) {
                view.click_timer = 0.0f;
                join_selected(game, view);
            } else {
                view.selected = index;
                view.click_index = index;
                view.click_timer = double_click_window;
            }
        }

        engine::ui::scroll_area_end(
            frame, widget_key("join-server-scroll"), list_area,
            {.content_height = list_height, .offset = offset}, opacity);
    }

    draw_toolbar(game, area, opacity, interactive);

    view.click_timer = std::max(0.0f, view.click_timer - frame.dt);
}

bool server_dialogs_open(const join_state &view) {
    return view.add_modal.target > 0.0f || view.add_modal.current > 0.0f ||
           view.delete_modal.target > 0.0f || view.delete_modal.current > 0.0f;
}
} // namespace manotete::game::ui
