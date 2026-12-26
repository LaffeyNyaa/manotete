#include "manotete/game/ui/server_list_page.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/list_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/server_rows.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::frame;
using engine::ui::point;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
namespace theme = engine::ui::theme;
} // namespace

std::array<std::string_view, 4> server_list_page::toolbar_labels() {
    return {
        engine::i18n::tr(engine::i18n::key::commonAdd),
        engine::i18n::tr(engine::i18n::key::commonRefresh),
        engine::i18n::tr(engine::i18n::key::commonDelete),
        engine::i18n::tr(engine::i18n::key::serverJoin),
    };
}

bool server_list_page::row_pressed(frame &frame, widget_id id, const rect &box,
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

    const float right_edge = box.right() - server_list_row_padding;

    const float players_column =
        std::min(server_list_players_width, std::max(54.0F, box.w * 0.2F));

    const float latency_column =
        std::min(server_list_latency_width, std::max(90.0F, box.w * 0.32F));

    const float text_width =
        std::max(48.0F, right_edge - latency_column - players_column -
                            (server_list_column_gap * 2.0F) -
                            (box.x + server_list_row_padding));

    const rect name_box{
        .x = box.x + server_list_row_padding,
        .y = box.y + server_list_row_padding_y,
        .w = text_width,
        .h = server_list_name_height,
    };

    const rect detail_box{
        .x = name_box.x,
        .y = name_box.bottom() + server_list_detail_gap,
        .w = text_width,
        .h = server_list_detail_height,
    };

    const rect latency_box{
        .x = right_edge - latency_column,
        .y = name_box.y,
        .w = latency_column,
        .h = server_list_name_height,
    };

    const rect players_box{
        .x = right_edge - latency_column - server_list_column_gap -
             players_column,
        .y = detail_box.y,
        .w = players_column,
        .h = server_list_detail_height,
    };

    const engine::ui::text_style name_style = engine::ui::make_text_style(
        theme::body_size,
        engine::ui::mix(theme::body_text, theme::body_text_hover, blend)
            .scaled_alpha(opacity),
        text_align::Left, server_list_name_height);

    const engine::ui::text_style detail_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Left, server_list_detail_height);

    const engine::ui::text_style latency_style = engine::ui::make_text_style(
        theme::small_size,
        (incompatible ? theme::error : theme::secondary).scaled_alpha(opacity),
        text_align::Right, server_list_name_height);

    const engine::ui::text_style players_style = engine::ui::make_text_style(
        theme::small_size, theme::secondary.scaled_alpha(opacity),
        text_align::Right, server_list_detail_height);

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

void server_list_page::open_add_dialog(join_state &view) {
    view.add_address.clear();
    view.add_error.clear();
    view.add_focus = true;
    view.add_modal.sync(true);
}

void server_list_page::open_delete_dialog(core::game &game, join_state &view) {
    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    if (view.selected >= servers.size()) {
        return;
    }

    const core::lobby_server &entry = servers.at(view.selected);

    const std::string label = server_rows::entry_label(
        game, view.selected, net::probe_status(game, entry.address));

    view.delete_index = view.selected;

    view.delete_text =
        engine::i18n::format(engine::i18n::key::dialogDeleteServer, label);

    view.delete_modal.sync(true);
}

void server_list_page::join_selected(core::game &game, join_state &view) {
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
void server_list_page::draw_toolbar(core::game &game, const rect &area,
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
            open_add_dialog(view);
            break;
        case 1:
            game.lobby().state().message.at(0) = '\0';
            game.refresh_saved_servers();
            break;
        case 2:
            game.lobby().state().message.at(0) = '\0';
            open_delete_dialog(game, view);
            break;
        case 3:
            join_selected(game, view);
            break;
        default:
            break;
        }
    }
}
} // namespace manotete::game::ui::detail
