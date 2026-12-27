#include "manotete/game/ui/cards.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/cards_types.h"
#include "manotete/game/ui/drag_list.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
bool message_modal_closed(const fade &modal) { return modal.released(); }

card_grid_layout measure_card_grid(const rect &area, std::size_t count,
                                   bool plus, const card_grid_style &style) {
    card_grid_layout layout;
    const float stride = style.width + style.gap;

    if (stride > 0.0F) {
        layout.columns = static_cast<std::size_t>(std::max(
            1, static_cast<int>(std::floor((area.w + style.gap) / stride))));
    }

    const std::size_t total = count + (plus ? 1U : 0U);

    layout.rows =
        layout.columns > 0 ? (total + layout.columns - 1) / layout.columns : 0;

    layout.height =
        static_cast<float>(layout.rows) * (style.height + style.gap);

    return layout;
}

card_grid_result cards_helpers::draw_card_grid(
    frame &frame, std::string_view family, const rect &area,
    const std::vector<card_view> &cards, std::string_view plus_label,
    const card_grid_style &style, reorder_list_view *reorder, float opacity) {
    card_grid_result result;

    if (cards.empty() && plus_label.empty()) {
        return result;
    }

    const card_grid_layout layout =
        measure_card_grid(area, cards.size(), !plus_label.empty(), style);

    const bool dragging = reorder != nullptr && drag_list_active(*reorder);

    const std::optional<std::size_t> dragged =
        dragging ? std::optional<std::size_t>{drag_list_dragged(*reorder)}
                 : std::nullopt;

    card_grid_drawer::sync_drag_slots(frame, cards, reorder, area, style,
                                      layout.columns, dragging, dragged);

    bool touch_started = false;

    for (std::size_t index = 0; index < cards.size(); ++index) {
        if (index == dragged) {
            continue;
        }

        const card_view &card = cards.at(index);

        const rect box = dragging ? reorder->slots.at(index)
                                  : card_grid_drawer::card_slot(
                                        area, index, layout.columns, style);

        card_grid_drawer::draw_grid_card(frame, family, index, card, box,
                                         reorder, dragging, touch_started,
                                         result, opacity);
    }

    if (!plus_label.empty()) {
        card_grid_drawer::draw_plus_card(frame, family, area, cards.size(),
                                         layout.columns, style, plus_label,
                                         dragging, result, opacity);
    }

    if (dragged.has_value() && *dragged < cards.size()) {
        card_grid_drawer::draw_dragged_card(frame, family, cards.at(*dragged),
                                            *dragged, *reorder, style, opacity);
    }

    if (reorder != nullptr && drag_list_active(*reorder) &&
        (frame.pointer().buttons().released ||
         frame.pointer().touch().finger_released)) {
        card_grid_drawer::apply_drop_result(*reorder, cards, result);
    }

    return result;
}
} // namespace manotete::game::ui
