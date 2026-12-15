#include "manotete/game/ui/action_group.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ranges>
#include <span>
#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
action_group measure_action_group(const engine::ui::frame_state &frame,
                                  const engine::ui::rect &content,
                                  std::span<const std::string_view> labels,
                                  const button_metrics &metrics, float gap,
                                  float row_height) {
    const float measured = std::ranges::max(
        labels | std::views::transform([&](std::string_view text) {
            return button_width(frame, text, metrics);
        }));

    for (std::size_t columns = labels.size(); columns > 1; --columns) {
        const float shared =
            (content.w - (gap * static_cast<float>(columns - 1))) /
            static_cast<float>(columns);

        if (measured <= shared) {
            return {
                .width = shared,
                .columns = columns,
                .gap = gap,
                .row_height = row_height,
            };
        }
    }

    return {
        .width = std::max(content.w, measured),
        .columns = 1,
        .gap = gap,
        .row_height = row_height,
    };
}

float action_group_band(const action_group &group, std::size_t count) {
    const float rows = std::max(
        1.0F,
        std::ceil(static_cast<float>(count) /
                  static_cast<float>(std::max<std::size_t>(1, group.columns))));

    return (rows * group.row_height) + ((rows - 1.0F) * group.gap);
}

engine::ui::rect action_group_cell(const action_group &group,
                                   const engine::ui::point &origin,
                                   std::size_t index) {
    const std::size_t columns = std::max<std::size_t>(1, group.columns);
    const std::size_t row = index / columns;
    const std::size_t column = index % columns;

    return {
        .x =
            origin.x + (static_cast<float>(column) * (group.width + group.gap)),
        .y = origin.y +
             (static_cast<float>(row) * (group.row_height + group.gap)),
        .w = group.width,
        .h = group.row_height,
    };
}
} // namespace manotete::game::ui
