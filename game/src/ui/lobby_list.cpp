#include "manotete/game/ui/lobby_list.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct server_row_labels;

struct lobby_list_local {
    static void open_delete_dialog(core::game &game, join_state &view);
    static void join_selected(core::game &game, join_state &view);

    static void draw_toolbar(core::game &game, const rect &area,
                             const action_group &group, float opacity,
                             bool interactive);

    static bool row_pressed(frame &frame, widget_id id, const rect &box,
                            const server_row_labels &labels, bool selected,
                            bool incompatible, float opacity);

    static void open_add_dialog(join_state &view);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::point;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
namespace theme = engine::ui::theme;

constexpr float panel_gap = 12.0F;
constexpr float local_panel_padding = 16.0F;
constexpr float toolbar_height = 40.0F;
constexpr float toolbar_gap = 12.0F;
constexpr float local_action_gap = 8.0F;
constexpr float row_height = 56.0F;
constexpr float local_row_gap = 6.0F;
constexpr float row_padding = 13.0F;
constexpr float row_padding_y = 8.0F;
constexpr float name_height = 22.0F;
constexpr float detail_gap = 2.0F;
constexpr float detail_height = 18.0F;
constexpr float latency_width = 130.0F;
constexpr float players_width = 72.0F;
constexpr float column_gap = 8.0F;
constexpr float empty_line = 30.0F;
constexpr float message_line = 22.0F;
constexpr float message_gap = 10.0F;
constexpr float double_click_window = 0.35F;

std::string unknown_value() {
    return std::string(engine::i18n::tr(engine::i18n::key::serverValueUnknown));
}

std::string entry_label(const core::game &game, std::size_t index,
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

/// The four texts of one server row; bundled because four adjacent string views
/// can silently be passed in the wrong slots.
struct server_row_labels {
    std::string_view name;
    std::string_view address;
    std::string_view players;
    std::string_view latency;
};

/// The probe status is a plain aggregate without an equality of its own, so
/// the cache compares the fields it reads.
/// @param left Left edge in logical pixels.
/// @param right Right edge in logical pixels.
/// @return True when same probe holds; false otherwise.
bool same_probe(const net::server_probe_status &left,
                const net::server_probe_status &right) {
    return left.reach == right.reach && left.name == right.name &&
           left.players == right.players && left.capacity == right.capacity &&
           left.latency_ms == right.latency_ms &&
           left.protocol_mismatch == right.protocol_mismatch;
}

/// The list rows carry the same few texts every frame, so the formatting runs
/// only when the probe, the stored entry or the language moved, and the sort
/// order is re-asked only when a probe that could change it did.
struct server_rows {
    static server_rows &instance() {
        static server_rows rows;
        return rows;
    }

    server_row_labels labels(core::game &game, std::size_t index,
                             const core::lobby_server &entry) {
        row &slot = slot_for(game, index, entry);

        return {
            .name = slot.name,
            .address = entry.address,
            .players = slot.players,
            .latency = slot.latency,
        };
    }

    /// The order only follows reach and latency, so a name-only probe answer
    /// rewrites no text row and triggers no resort.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return The resulting collection, empty when there is nothing to report.
    /// @throws std::bad_alloc when allocating state or buffers.
    const std::vector<std::size_t> &order(core::game &game) {
        const std::vector<core::lobby_server> &servers =
            game.settings().lobby_servers;

        rows.resize(servers.size());

        bool changed = sort_order.size() != servers.size();

        for (std::size_t index = 0; index < servers.size(); ++index) {
            const net::server_probe_status &status =
                probe(game, servers.at(index).address);

            row &slot = rows.at(index);

            if (slot.ordered_reach != status.reach ||
                slot.ordered_latency_ms != status.latency_ms) {
                changed = true;
            }

            slot.ordered_reach = status.reach;
            slot.ordered_latency_ms = status.latency_ms;
        }

        if (changed) {
            sort_order = net::server_display_order(game);
        }

        return sort_order;
    }

    /// Reach of the last cached probe; `labels` refreshes it for the row.
    /// @param index Zero-based index into the surrounding list.
    /// @return True when the operation succeeded; false on refusal or failure.
    [[nodiscard]] bool incompatible(std::size_t index) const {
        return rows.at(index).probe.reach == net::server_reach::Incompatible;
    }

    struct row {
        net::server_probe_status probe;

        /// The last probe the sort order saw. It stays apart from `probe`:
        /// storing the fresh status here would also mark the labels as
        /// current and leave a row showing an old count or the pending
        /// placeholder after the probe answers.
        net::server_reach ordered_reach = net::server_reach::Unknown;

        std::uint32_t ordered_latency_ms = 0;
        std::string entry_name;
        std::string entry_address;
        std::string language;
        std::string name;
        std::string players;
        std::string latency;
    };

    /// The browser answers with a reference; the by-value net wrapper would
    /// copy the probe's name on every visible row of every frame.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param address Borrowed UTF-8 text; must outlive the call.
    static const net::server_probe_status &probe(const core::game &game,
                                                 std::string_view address) {
        if (game.server_browser() == nullptr) {
            static const net::server_probe_status unknown;
            return unknown;
        }

        return game.server_browser()->status(address);
    }

    row &slot_for(core::game &game, std::size_t index,
                  const core::lobby_server &entry) {
        rows.resize(game.settings().lobby_servers.size());

        row &slot = rows.at(index);
        const net::server_probe_status &status = probe(game, entry.address);
        const std::string_view code = engine::i18n::locale::language();

        if (!same_probe(slot.probe, status) || slot.entry_name != entry.name ||
            slot.entry_address != entry.address || slot.language != code) {
            slot.probe = status;
            slot.entry_name = entry.name;
            slot.entry_address = entry.address;
            slot.language = std::string(code);
            slot.name = entry_label(game, index, status);
            slot.players = players_text(status);
            slot.latency = latency_text(status);
        }

        return slot;
    }

    std::vector<row> rows;
    std::vector<std::size_t> sort_order;
};

bool lobby_list_local::row_pressed(frame &frame, widget_id id, const rect &box,
                                   const server_row_labels &labels,
                                   bool selected, bool incompatible,
                                   float opacity) {
    const std::string_view name = labels.name;
    const std::string_view address = labels.address;
    const std::string_view players = labels.players;
    const std::string_view latency = labels.latency;

    const row_paint paint = list_row_helpers::list_row(
        frame, id, box, {.selected = selected}, opacity);

    const float blend = paint.blend;

    const float right_edge = box.right() - row_padding;

    const float players_column =
        std::min(players_width, std::max(54.0F, box.w * 0.2F));

    const float latency_column =
        std::min(latency_width, std::max(90.0F, box.w * 0.32F));

    const float text_width =
        std::max(48.0F, right_edge - latency_column - players_column -
                            (column_gap * 2.0F) - (box.x + row_padding));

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
        theme::body_size,
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend)
            .scaled_alpha(opacity),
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

    frame.surfaces().text().elide(name, name_style, name_box.w, elided);

    frame.surfaces().text().draw(frame.surfaces().draw(), elided, name_box,
                                 name_style);

    frame.surfaces().text().elide(address, detail_style, detail_box.w, elided);

    frame.surfaces().text().draw(frame.surfaces().draw(), elided, detail_box,
                                 detail_style);

    frame.surfaces().text().elide(latency, latency_style, latency_box.w,
                                  elided);

    frame.surfaces().text().draw(frame.surfaces().draw(), elided, latency_box,
                                 latency_style);

    frame.surfaces().text().elide(players, players_style, players_box.w,
                                  elided);

    frame.surfaces().text().draw(frame.surfaces().draw(), elided, players_box,
                                 players_style);

    return paint.pressed;
}

void lobby_list_local::open_add_dialog(join_state &view) {
    view.add_address.clear();
    view.add_error.clear();
    view.add_focus = true;
    view.add_modal.sync(true);
}

void lobby_list_local::open_delete_dialog(core::game &game, join_state &view) {
    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    if (view.selected >= servers.size()) {
        return;
    }

    const core::lobby_server &entry = servers.at(view.selected);

    const std::string label = entry_label(
        game, view.selected, net::probe_status(game, entry.address));

    view.delete_index = view.selected;

    view.delete_text =
        engine::i18n::format(engine::i18n::key::dialogDeleteServer, label);

    view.delete_modal.sync(true);
}

void lobby_list_local::join_selected(core::game &game, join_state &view) {
    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    if (view.selected >= servers.size()) {
        return;
    }

    const core::lobby_server &entry = servers.at(view.selected);

    if (net::probe_status(game, entry.address).reach ==
        net::server_reach::Incompatible) {
        return;
    }

    store_text(game.lobby().state().join_address, entry.address);

    if (!game.start_join()) {
        game.refresh_saved_servers();
    }
}

std::array<std::string_view, 4> toolbar_labels() {
    return {
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::commonRefresh),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::serverJoin),
    };
}

/// The server toolbar's four actions form one equal-width group that fills the
/// page and folds onto more rows when the labels grow, so nothing clips or
/// spills past the edge. Here the delete action is a plain neutral button (only
/// the confirmation stays red); Join keeps its primary emphasis. `group`
/// carries the shared width the caller measured for the same band it reserved.
/// @param game Game services supplying state, settings and engine handles.
/// @param area Screen rectangle in logical pixels.
/// @param group Read-only action_group borrowed for the call.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param interactive True to enable interactive; false to leave it off.
/// @throws std::exception when a called operation fails or allocates.
void lobby_list_local::draw_toolbar(core::game &game, const rect &area,
                                    const action_group &group, float opacity,
                                    bool interactive) {
    frame &frame = game.ui()->frame();
    join_state &view = *game.join_view();

    const std::array<std::string_view, 4> labels = toolbar_labels();

    const std::array<widget_id, 4> ids{
        widget_key("join-add"),
        widget_key("join-refresh"),
        widget_key("join-delete"),
        widget_key("join-connect"),
    };

    const bool empty = game.settings().lobby_servers.empty();

    const bool incompatible =
        !empty &&
        net::probe_status(
            game, game.settings().lobby_servers.at(view.selected).address)
                .reach == net::server_reach::Incompatible;

    const std::array<bool, 4> disabled{
        false,
        empty,
        empty,
        empty || incompatible,
    };

    const float top = area.bottom() - action_group_band(group, labels.size());

    for (std::size_t index = 0; index < labels.size(); ++index) {
        const rect box =
            action_group_cell(group, point{.x = area.x, .y = top}, index);

        engine::ui::button_style style;
        style.primary = index == 3;
        style.disabled = disabled.at(index) || !interactive;
        style.alpha = opacity;

        if (!frame.buttons().button(ids.at(index), box, labels.at(index),
                                    style) ||
            disabled.at(index) || !interactive) {
            continue;
        }

        switch (index) {
        case 0:
            game.lobby().state().message.at(0) = '\0';
            lobby_list_local::open_add_dialog(view);
            break;
        case 1:
            game.lobby().state().message.at(0) = '\0';
            game.refresh_saved_servers();
            break;
        case 2:
            game.lobby().state().message.at(0) = '\0';
            lobby_list_local::open_delete_dialog(game, view);
            break;
        case 3:
            lobby_list_local::join_selected(game, view);
            break;
        default:
            break;
        }
    }
}
} // namespace

void ui::lobby_host::draw_server_rows(core::game &game, frame &frame,
                                      const rect &list_area, float opacity,
                                      bool interactive) {
    join_state &view = *game.join_view();

    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    const std::vector<std::size_t> &order = server_rows::instance().order(game);

    const float step = row_height + local_row_gap;

    const float list_height =
        (static_cast<float>(order.size()) * step) - local_row_gap;

    const float offset = frame.scrolling().scroll_area(
        widget_key("join-server-scroll"), list_area, list_height);

    const rect viewport = list_area;

    // A visible bar owns the strip at the view's right edge, so rows stop
    // short of it instead of painting under the thumb.
    const float row_width =
        engine::ui::widget_detail::scroll_content_width(list_area, list_height);

    for (std::size_t position = 0; position < order.size(); ++position) {
        const std::size_t index = order.at(position);

        const rect row{
            .x = list_area.x,
            .y = list_area.y + 1.0F - offset +
                 (static_cast<float>(position) * step),
            .w = row_width,
            .h = row_height,
        };

        if (row.bottom() < viewport.y || row.y > viewport.bottom()) {
            continue;
        }

        const core::lobby_server &entry = servers.at(index);

        const server_row_labels row_labels =
            server_rows::instance().labels(game, index, entry);

        const bool pressed = lobby_list_local::row_pressed(
            frame, widget_key("join-server", index), row, row_labels,
            view.selected == index, server_rows::instance().incompatible(index),
            opacity);

        if (!pressed || !interactive) {
            continue;
        }

        if (view.click_timer > 0.0F && view.click_index == index) {
            view.click_timer = 0.0F;
            lobby_list_local::join_selected(game, view);
        } else {
            view.selected = index;
            view.click_index = index;
            view.click_timer = double_click_window;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("join-server-scroll"), list_area,
        {.content_height = list_height, .offset = offset}, opacity);
}

void ui::lobby_host::draw_server_list(float opacity, bool interactive) const {
    core::game &game = owner();
    frame &frame = game.ui()->frame();
    join_state &view = *game.join_view();

    const rect area = page_area(frame);
    const std::array<std::string_view, 4> labels = toolbar_labels();

    const action_group group = measure_action_group(
        frame, area, labels, button_metrics{.size = theme::body_size},
        local_action_gap, toolbar_height);

    const float toolbar_space =
        action_group_band(group, labels.size()) + toolbar_gap;

    rect panel = page_body(frame, panel_gap);
    panel.h -= toolbar_space;

    frame.surfaces().panel_surface(
        panel, {.face = theme::panel, .line = theme::border}, opacity);

    const rect content = panel.inset(local_panel_padding);

    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    rect list_area = content;

    if (game.lobby().state().message.at(0) != '\0') {
        screen_helpers::label_elided(
            frame,
            {.x = content.x, .y = content.y, .w = content.w, .h = message_line},
            game.lobby().state().message.data(), theme::body_size,
            theme::error.scaled_alpha(opacity));

        list_area.y += message_line + message_gap;
        list_area.h -= message_line + message_gap;
    }

    if (servers.empty()) {
        screen_helpers::label(
            frame,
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

        draw_server_rows(game, frame, list_area, opacity, interactive);
    }

    lobby_list_local::draw_toolbar(game, area, group, opacity, interactive);

    view.click_timer = std::max(0.0F, view.click_timer - frame.metrics().dt());
}

bool server_dialogs_open(const join_state &view) {
    return view.add_modal.alive() || view.delete_modal.alive();
}
} // namespace manotete::game::ui
