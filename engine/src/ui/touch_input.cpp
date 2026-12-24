#include "manotete/engine/ui/touch_input.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <utility>

namespace manotete::engine::ui::touch_detail {
namespace {
struct touch_helpers {
    static float distance(point first, point second) {
        return std::hypot(first.x - second.x, first.y - second.y);
    }

    static point midpoint(point first, point second) {
        return {
            .x = (first.x + second.x) * 0.5F,
            .y = (first.y + second.y) * 0.5F,
        };
    }

    static std::size_t find_finger(const state &value, std::uint64_t id) {
        const std::span active(value.fingers.data(), value.count);

        // The span iterator is a class, so the qualified-auto suggestion does
        // not compile here.
        // NOLINTNEXTLINE(readability-qualified-auto)
        const auto found = std::ranges::find_if(
            active, [id](const finger &entry) { return entry.id == id; });

        return static_cast<std::size_t>(std::distance(active.begin(), found));
    }

    static void remove_finger(state &value, std::size_t index) {
        const std::span active(value.fingers.data(), value.count);

        const std::span tail = active.subspan(index);

        std::ranges::rotate(tail, tail.begin() + 1);

        --value.count;
        value.fingers.at(value.count) = {};
    }

    static void update_pinch(state &value) {
        if (value.count < 2) {
            value.pinching = false;
            value.pinch_distance = 0.0F;
            return;
        }

        const point center = midpoint(value.fingers.at(0).position,
                                      value.fingers.at(1).position);

        const float separation = distance(value.fingers.at(0).position,
                                          value.fingers.at(1).position);

        value.zoom_anchor = center;

        if (value.pinching && value.pinch_distance > 0.0F &&
            separation > 0.0F) {
            value.zoom_scale *= separation / value.pinch_distance;
        }

        value.pinch_distance = separation;
        value.pinching = true;
        value.suppress_click = true;
        value.long_press_fired = true;
    }
};
} // namespace

void state::begin_frame(std::uint64_t now_ms, touch_gesture &output) {
    auto &value = *this;
    output = {};
    output.pan_delta = value.pan_delta;
    output.zoom_scale = value.zoom_scale;
    output.zoom_anchor = value.zoom_anchor;
    output.panning = value.panning;
    output.pinching = value.pinching;
    output.suppress_click = value.suppress_click;
    output.tap_pending = value.tap_pending;
    output.finger_down = value.count > 0;
    output.finger_released = value.released;
    value.released = false;

    value.pan_delta = {};
    value.zoom_scale = 1.0F;

    if (value.count == 1 && !value.panning && !value.pinching &&
        !value.long_press_fired &&
        now_ms - value.fingers.at(0).started_ms >= long_press_ms) {
        value.long_press_fired = true;
        value.suppress_click = true;
        output.long_pressed = true;
        output.long_press_position = value.fingers.at(0).position;
        output.suppress_click = true;
    }
}

void state::down(std::uint64_t id, point position, std::uint64_t now_ms) {
    auto &value = *this;

    if (value.count == maximum_fingers ||
        touch_helpers::find_finger(value, id) != value.count) {
        return;
    }

    if (value.count == 0) {
        value = {};
    }

    finger &active = value.fingers.at(value.count++);
    active.id = id;
    active.position = position;
    active.start = position;
    active.started_ms = now_ms;

    if (value.count >= 2) {
        value.panning = false;
        touch_helpers::update_pinch(value);
    }
}

void state::move(std::uint64_t id, point position) {
    auto &value = *this;
    const std::size_t index = touch_helpers::find_finger(value, id);

    if (index == value.count) {
        return;
    }

    finger &active = value.fingers.at(index);
    const point previous = active.position;
    active.position = position;

    if (value.count >= 2) {
        touch_helpers::update_pinch(value);
        return;
    }

    if (touch_helpers::distance(position, active.start) > drag_threshold) {
        value.panning = true;
        value.suppress_click = true;
        value.long_press_fired = true;
    }

    if (value.panning) {
        value.pan_delta.x += position.x - previous.x;
        value.pan_delta.y += position.y - previous.y;
    }
}

void state::up(std::uint64_t id) {
    auto &value = *this;
    const std::size_t index = touch_helpers::find_finger(value, id);

    if (index == value.count) {
        return;
    }

    const bool was_single = value.count == 1;
    touch_helpers::remove_finger(value, index);

    if (was_single) {
        value.tap_pending = !value.suppress_click;
        value.panning = false;
        value.released = true;

        return;
    }

    value.suppress_click = true;
    value.tap_pending = false;
    touch_helpers::update_pinch(value);
}

void state::cancel() {
    auto &value = *this;
    value = {};
    value.suppress_click = true;
    value.released = true;
}
} // namespace manotete::engine::ui::touch_detail
