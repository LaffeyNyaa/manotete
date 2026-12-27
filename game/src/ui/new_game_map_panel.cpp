#include "manotete/game/ui/new_game_map_panel.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/new_game_metrics.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"

namespace manotete::game::ui {
namespace {
/// One settled map grid: how many columns it uses and the band height it needs.
struct map_grid {
    std::size_t columns = 1;
    float height = 0.0F;
};

/// What a map grid is asked to fit: how many cards and in how wide a band.
struct map_grid_request {
    std::size_t count = 0;
    float width = 0.0F;
};

using engine::ui::frame;
using engine::ui::rect;
namespace i18n = engine::i18n;
namespace theme = engine::ui::theme;

constexpr float map_grid_gap = 4.0F;
constexpr float map_empty_height = 22.0F;

constexpr card_grid_style map_grid_style{
    .width = map_card_size,
    .height = map_card_size,
    .gap = map_card_gap,
};

map_grid layout_maps(const map_grid_request &request) {
    std::size_t columns = 1;

    if (request.width > map_card_size) {
        columns = static_cast<std::size_t>((request.width + map_card_gap) /
                                           (map_card_size + map_card_gap));
    }

    const std::size_t rows = (request.count + columns - 1) / columns;

    const float height =
        rows == 0
            ? 0.0F
            : (static_cast<float>(rows) * (map_card_size + map_card_gap)) -
                  map_card_gap;

    return {.columns = columns, .height = height};
}

float maps_content_height(const map_grid &grid) {
    return section_height + map_grid_gap + grid.height +
           (new_game_panel_padding * 2.0F);
}
} // namespace

struct new_game_map_panel::impl {};

new_game_map_panel::new_game_map_panel() : impl_(std::make_unique<impl>()) {}

new_game_map_panel::~new_game_map_panel() = default;

void new_game_map_panel::draw(frame &frame, core::game &game, const rect &panel,
                              bool assets_ready, float opacity) {
    const rect interior = panel.inset(theme::stroke);
    const rect base = interior.inset(new_game_panel_padding);
    const std::vector<data::map> &maps = game.data()->maps();

    float grid_width = base.w;

    map_grid grid = layout_maps({.count = maps.size(), .width = grid_width});

    float content_height = maps_content_height(grid);

    // Only a scrolling grid repays the bar's gutter; a grid that fits keeps
    // the full width and its measured column count.
    if (engine::ui::scrolls(interior, content_height)) {
        grid_width = std::max(1.0F, base.w - engine::ui::scroll_gutter);
        grid = layout_maps({.count = maps.size(), .width = grid_width});
        content_height = maps_content_height(grid);
    }

    const float usable_width =
        engine::ui::scroll_content_width(interior, content_height);

    const rect inner{
        .x = base.x,
        .y = base.y,
        .w = std::max(1.0F, usable_width - (new_game_panel_padding * 2.0F)),
        .h = base.h,
    };

    const float offset = frame.scrolling().scroll_area(
        widget_key("new-maps"), interior, content_height);

    form_helpers::section_title(frame, inner, inner.y - offset,
                                i18n::tr(i18n::key::pickMap));

    const float hint_top = inner.y + section_height + map_grid_gap - offset;

    if (maps.empty()) {
        screen_helpers::field_label(
            frame,
            {.x = inner.x, .y = hint_top, .w = inner.w, .h = map_empty_height},
            i18n::tr(i18n::key::hintCreateMapFirst));
    } else if (!assets_ready) {
        screen_helpers::field_label(
            frame,
            {.x = inner.x, .y = hint_top, .w = inner.w, .h = map_empty_height},
            i18n::tr(i18n::key::loadingTitle));
    } else {
        std::vector<card_view> cards;

        cards.reserve(maps.size());

        for (std::size_t index = 0; index < maps.size(); ++index) {
            const data::map &entry = maps.at(index);
            const image cover = game.screens_ui().load_image(entry.thumbnail);

            card_view card;

            card.name = entry.name;
            card.image = cover.texture;
            card.image_aspect = cover.aspect();
            card.fit = card_fit::Cover;

            card.selected = game.lobby().state().map_selected &&
                            game.lobby().state().map_index == index;

            cards.push_back(card);
        }

        const card_grid_result grid_result = cards_helpers::draw_card_grid(
            frame, "map-card",
            {.x = inner.x, .y = hint_top, .w = grid_width, .h = grid.height},
            cards, "", map_grid_style, nullptr, opacity);

        if (grid_result.pressed.has_value()) {
            game.lobby().state().map_index = *grid_result.pressed;
            game.lobby().state().map_selected = true;
        }
    }

    frame.scrolling().scroll_area_end(
        widget_key("new-maps"), interior,
        {.content_height = content_height, .offset = offset}, 1.0F);
}
} // namespace manotete::game::ui
