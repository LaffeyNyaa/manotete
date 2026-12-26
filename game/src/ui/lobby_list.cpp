#include "manotete/game/ui/lobby_list.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/lobby_list_internal_types.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/server_list_page.h"
#include "manotete/game/ui/server_rows.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
namespace theme = engine::ui::theme;
} // namespace

void ui::lobby_host::draw_server_rows(core::game &game, frame &frame,
                                      const rect &list_area, float opacity,
                                      bool interactive) {
    join_state &view = *game.join_view();

    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    const std::vector<std::size_t> &order =
        detail::server_rows::instance().order(game);

    const float step = server_list_row_height + server_list_row_gap;

    const float list_height =
        (static_cast<float>(order.size()) * step) - server_list_row_gap;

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
            .h = server_list_row_height,
        };

        if (row.bottom() < viewport.y || row.y > viewport.bottom()) {
            continue;
        }

        const core::lobby_server &entry = servers.at(index);

        const server_row_labels row_labels =
            detail::server_rows::instance().labels(game, index, entry);

        const bool pressed = detail::server_list_page::row_pressed(
            frame, widget_key("join-server", index), row, row_labels,
            view.selected == index,
            detail::server_rows::instance().incompatible(index), opacity);

        if (!pressed || !interactive) {
            continue;
        }

        if (view.click_timer > 0.0F && view.click_index == index) {
            view.click_timer = 0.0F;
            detail::server_list_page::join_selected(game, view);
        } else {
            view.selected = index;
            view.click_index = index;
            view.click_timer = server_list_double_click_window;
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

    const std::array<std::string_view, 4> labels =
        detail::server_list_page::toolbar_labels();

    const action_group group = measure_action_group(
        frame, area, labels, button_metrics{.size = theme::body_size},
        server_list_action_gap, server_list_toolbar_height);

    const float toolbar_space =
        action_group_band(group, labels.size()) + server_list_toolbar_gap;

    rect panel = page_body(frame, server_list_panel_gap);
    panel.h -= toolbar_space;

    frame.surfaces().panel_surface(
        panel, {.face = theme::panel, .line = theme::border}, opacity);

    const rect content = panel.inset(server_list_padding);

    const std::vector<core::lobby_server> &servers =
        game.settings().lobby_servers;

    rect list_area = content;

    if (game.lobby().state().message.at(0) != '\0') {
        screen_helpers::label_elided(frame,
                                     {
                                         .x = content.x,
                                         .y = content.y,
                                         .w = content.w,
                                         .h = server_list_message_line,
                                     },
                                     game.lobby().state().message.data(),
                                     theme::body_size,
                                     theme::error.scaled_alpha(opacity));

        list_area.y += server_list_message_line + server_list_message_gap;
        list_area.h -= server_list_message_line + server_list_message_gap;
    }

    if (servers.empty()) {
        screen_helpers::label(
            frame,
            {
                .x = list_area.x,
                .y = list_area.y,
                .w = list_area.w,
                .h = server_list_empty_line,
            },
            engine::i18n::tr(engine::i18n::key::serverListEmpty),
            theme::body_size, theme::secondary.scaled_alpha(opacity));
    } else {
        if (view.selected >= servers.size()) {
            view.selected = servers.size() - 1;
        }

        draw_server_rows(game, frame, list_area, opacity, interactive);
    }

    detail::server_list_page::draw_toolbar(game, area, group, opacity,
                                           interactive);

    view.click_timer = std::max(0.0F, view.click_timer - frame.metrics().dt());
}

bool server_dialogs_open(const join_state &view) {
    return view.add_modal.alive() || view.delete_modal.alive();
}
} // namespace manotete::game::ui
