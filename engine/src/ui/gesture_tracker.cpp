#include "manotete/engine/ui/gesture_tracker.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>

namespace manotete::engine::ui::detail {
float gesture_tracker::distance(point first, point second) {
    return std::hypot(first.x - second.x, first.y - second.y);
}

point gesture_tracker::midpoint(point first, point second) {
    return {
        .x = (first.x + second.x) * 0.5F,
        .y = (first.y + second.y) * 0.5F,
    };
}

std::size_t gesture_tracker::find_finger(const touch_detail::state &value,
                                         std::uint64_t id) {
    const std::span active(value.fingers.data(), value.count);

    // The span iterator is a class, so the qualified-auto suggestion does
    // not compile here.
    // NOLINTNEXTLINE(readability-qualified-auto)
    const auto found =
        std::ranges::find_if(active, [id](const touch_detail::finger &entry) {
            return entry.id == id;
        });

    return static_cast<std::size_t>(std::distance(active.begin(), found));
}

void gesture_tracker::remove_finger(touch_detail::state &value,
                                    std::size_t index) {
    const std::span active(value.fingers.data(), value.count);

    const std::span tail = active.subspan(index);

    std::ranges::rotate(tail, tail.begin() + 1);

    --value.count;
    value.fingers.at(value.count) = {};
}

void gesture_tracker::update_pinch(touch_detail::state &value) {
    if (value.count < 2) {
        value.pinching = false;
        value.pinch_distance = 0.0F;
        return;
    }

    const point center =
        midpoint(value.fingers.at(0).position, value.fingers.at(1).position);

    const float separation =
        distance(value.fingers.at(0).position, value.fingers.at(1).position);

    value.zoom_anchor = center;

    if (value.pinching && value.pinch_distance > 0.0F && separation > 0.0F) {
        value.zoom_scale *= separation / value.pinch_distance;
    }

    value.pinch_distance = separation;
    value.pinching = true;
    value.suppress_click = true;
    value.long_press_fired = true;
}
} // namespace manotete::engine::ui::detail
