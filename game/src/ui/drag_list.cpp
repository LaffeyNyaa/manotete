#include "manotete/game/ui/drag_list.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace manotete::game::ui {
namespace {
constexpr float slot_follow_speed = 18.0F;
constexpr float slot_snap_distance = 0.5F;
} // namespace

void drag_list_helpers::drag_list_begin(reorder_list_view &view,
                                        std::size_t index,
                                        const engine::ui::point &at,
                                        const engine::ui::rect &slot) {
    view.dragging = true;
    view.moved = false;
    view.dragged = index;
    view.drop = index;
    view.press_x = at.x - slot.x;
    view.press_y = at.y - slot.y;
    view.touch_drag = false;
    view.slots.clear();
}

void drag_list_helpers::drag_list_begin_touch(reorder_list_view &view,
                                              std::size_t index,
                                              const engine::ui::rect &slot) {
    view.dragging = true;
    view.moved = false;
    view.dragged = index;
    view.drop = index;
    view.press_x = slot.w * 0.5F;
    view.press_y = slot.h * 0.5F;
    view.touch_drag = true;
    view.slots.clear();
}

bool drag_list_active(const reorder_list_view &view) { return view.dragging; }

std::size_t drag_list_dragged(const reorder_list_view &view) {
    return view.dragged;
}

engine::ui::rect drag_list_box(const reorder_list_view &view,
                               const engine::ui::rect &size,
                               const engine::ui::point &at) {
    return {
        .x = at.x - view.press_x,
        .y = at.y - view.press_y,
        .w = size.w,
        .h = size.h,
    };
}

void drag_list_helpers::drag_list_hover(reorder_list_view &view,
                                        std::size_t slot) {
    if (!view.dragging) {
        return;
    }

    view.moved = true;
    view.drop = slot;
}

std::size_t drag_list_slot(const reorder_list_view &view, std::size_t index) {
    if (!view.dragging || view.dragged == view.drop) {
        return index;
    }

    const std::size_t from = view.dragged;
    const std::size_t to = view.drop;

    if (index == from) {
        return to;
    }

    if (from < to) {
        return index > from && index <= to ? index - 1 : index;
    }

    return index >= to && index < from ? index + 1 : index;
}

void drag_list_helpers::drag_list_animate(
    reorder_list_view &view, float delta,
    const std::vector<engine::ui::rect> &cells, std::size_t count) {
    if (!view.dragging || count == 0 || cells.size() < count) {
        view.slots.clear();
        return;
    }

    if (view.slots.size() != count) {
        view.slots.assign(cells.begin(),
                          cells.begin() + static_cast<std::ptrdiff_t>(count));
    }

    const float amount = 1.0F - std::exp(-slot_follow_speed * delta);

    for (std::size_t index = 0; index < count; ++index) {
        const engine::ui::rect &target = cells.at(drag_list_slot(view, index));
        engine::ui::rect &box = view.slots.at(index);

        box.x += (target.x - box.x) * amount;
        box.y += (target.y - box.y) * amount;

        if (std::fabs(target.x - box.x) < slot_snap_distance &&
            std::fabs(target.y - box.y) < slot_snap_distance) {
            box.x = target.x;
            box.y = target.y;
        }
    }
}

std::optional<std::size_t>
drag_list_helpers::drag_list_end(reorder_list_view &view) {
    if (!view.dragging) {
        return std::nullopt;
    }

    const std::optional<std::size_t> pressed =
        (view.moved || view.touch_drag)
            ? std::nullopt
            : std::optional<std::size_t>{view.dragged};

    view.dragging = false;
    view.moved = false;
    view.touch_drag = false;
    view.drop = view.dragged;
    view.slots.clear();

    return pressed;
}
} // namespace manotete::game::ui
