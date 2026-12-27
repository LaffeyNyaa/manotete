#include "manotete/game/ui/role_select_page.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/net/lobby.h"
#include "manotete/game/net/session.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/role_grid_cache.h"
#include "manotete/game/ui/room_count.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;

namespace theme = engine::ui::theme;

engine::ui::text_style summary_style() {
    return engine::ui::make_text_style(theme::body_size, theme::secondary,
                                       engine::ui::text_align::Left,
                                       role_select_page::role_summary_line);
}
} // namespace

void role_select_page::draw_summary(frame &frame, const net::session &current,
                                    const engine::ui::point &at) {
    const std::string players_text =
        format_room_count(static_cast<unsigned>(current.room().people_count()),
                          static_cast<unsigned>(current.room().capacity));

    const std::array<std::string_view, 3> values = {
        current.room().room_name,
        current.room().map_name,
        players_text,
    };

    const engine::ui::text_style style = summary_style();

    const float right = std::min(
        at.x + 1240.0F, static_cast<float>(frame.metrics().dp_width()));

    float x = at.x;

    for (const std::string_view &value : values) {
        if (x >= right) {
            break;
        }

        frame.surfaces().text().draw(
            frame.surfaces().draw(), value,
            {
                .x = x,
                .y = at.y,
                .w = right - x,
                .h = role_select_page::role_summary_line,
            },
            style);

        x += frame.surfaces().text().measure(value, style) +
             role_select_page::role_summary_spacing;
    }
}

void role_select_page::claim(core::game &game, const net::playable_role &role) {
    if (!game.claim_role(role)) {
        return;
    }

    game.reset_play();
    game.screens().set_screen(core::screen::Loading);
}

void role_select_page::draw_role_grid(
    core::game &game, frame &frame,
    const role_select_page::role_select_boxes &boxes) {
    const rect &scroll = boxes.scroll;

    const float frame_inset =
        theme::stroke + role_select_page::role_scroll_padding;

    const std::vector<net::playable_role> &roles =
        role_grid_cache::instance().synced_roles(game);

    const float full_width = scroll.w - (frame_inset * 2.0F);

    const card_grid_style style{
        .width = role_select_page::role_card_width + (theme::stroke * 2.0F),
        .height = role_select_page::role_card_height + (theme::stroke * 2.0F),
        .gap = role_select_page::role_card_margin,
    };

    const card_grid_layout probe =
        measure_card_grid({.x = 0.0F, .y = 0.0F, .w = full_width, .h = 0.0F},
                          roles.size(), false, style);

    // The scrollbar paints inside the panel, so a grid that scrolls is measured
    // again at the gutter-free width.
    const float grid_width =
        engine::ui::scroll_content_width(scroll, probe.height) -
        (frame_inset * 2.0F);

    const card_grid_layout layout =
        measure_card_grid({.x = 0.0F, .y = 0.0F, .w = grid_width, .h = 0.0F},
                          roles.size(), false, style);

    const rect content{
        .x = scroll.x + frame_inset,
        .y = scroll.y + frame_inset,
        .w = grid_width,
        .h = scroll.h - (frame_inset * 2.0F),
    };

    const engine::ui::widget_id scroll_id = widget_key("role-scroll");

    const float offset =
        frame.scrolling().scroll_area(scroll_id, scroll, layout.height);

    std::vector<card_view> &cards =
        role_grid_cache::instance().refresh_cards(game, roles);

    const card_grid_result grid_result =
        cards_helpers::draw_card_grid(frame, "role-card",
                                      {
                                          .x = content.x,
                                          .y = content.y - offset,
                                          .w = grid_width,
                                          .h = layout.height,
                                      },
                                      cards, "", style);

    if (grid_result.pressed.has_value()) {
        claim(game, roles.at(*grid_result.pressed));
    }

    if (roles.empty()) {
        screen_helpers::label(
            frame,
            {
                .x = content.x,
                .y = content.y +
                     static_cast<float>(role_select_page::role_empty_gap),
                .w = content.w,
                .h = role_select_page::role_summary_line,
            },
            engine::i18n::tr(engine::i18n::key::roleSelectEmpty),
            theme::body_size, theme::secondary, text_align::Center);
    }

    frame.scrolling().scroll_area_end(
        scroll_id, scroll, {.content_height = layout.height, .offset = offset});
}

void role_select_page::draw_observer_button(
    core::game &game, frame &frame,
    const role_select_page::role_select_boxes &boxes, bool leaving) {
    const rect &body = boxes.body;

    const std::string_view observer_label =
        engine::i18n::tr(engine::i18n::key::roleSelectObserver);

    const float observer_width =
        std::max(260.0F, button_width(frame, observer_label,
                                      {.size = theme::body_size}));

    const rect observer_box{
        .x = body.right() - observer_width,
        .y = body.bottom() - role_select_page::role_observer_button_height,
        .w = observer_width,
        .h = role_select_page::role_observer_button_height,
    };

    engine::ui::button_style observer_style;
    observer_style.font_size = theme::body_size;

    if (!leaving &&
        frame.buttons().button(widget_key("role-observer"), observer_box,
                               observer_label, observer_style) &&
        game.observe_room()) {
        game.reset_play();
        game.screens().set_screen(core::screen::Loading);
    }
}

void role_select_page::draw_role_select_cards(
    core::game &game, frame &frame,
    const role_select_page::role_select_boxes &boxes, bool leaving) {
    draw_role_grid(game, frame, boxes);
    draw_observer_button(game, frame, boxes, leaving);
}
} // namespace manotete::game::ui
