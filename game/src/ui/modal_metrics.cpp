#include "manotete/game/ui/modal_metrics.h"

#include <algorithm>

namespace manotete::game::ui {
modal_list_layout list_layout(const modal_layout_input &input) {
    const float available = input.viewport_height - (input.margin * 2.0F) -
                            input.dialog_overhead - input.fixed_body;

    const float list_height =
        input.clamp_to_viewport
            ? std::min(input.rows_height, std::max(0.0F, available))
            : input.rows_height;

    const float list_top = input.content_y + input.header_height;

    return {
        .height = input.dialog_overhead + input.fixed_body + list_height,
        .list_height = list_height,
        .list_y = list_top,
        .footer_top = list_top + list_height + input.footer_gap,
    };
}
} // namespace manotete::game::ui
