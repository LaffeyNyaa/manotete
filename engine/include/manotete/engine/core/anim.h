#pragma once

#include <cmath>

namespace manotete::engine::core {

/** Moves a value toward a target at a constant speed without overshooting. */
inline float approach(float current, float target, float delta_time,
                      float speed) {
    const float step = delta_time * speed;

    if (current < target) {
        current += step;
        return current > target ? target : current;
    }

    if (current > target) {
        current -= step;
        return current < target ? target : current;
    }

    return current;
}

/** Eases a value toward a target with a frame-rate-independent exponential
    curve, so motion slows down smoothly as it settles. */
inline float ease(float current, float target, float delta_time, float rate) {
    if (delta_time <= 0.0f) {
        return current;
    }

    const float next =
        target + (current - target) * std::exp(-rate * delta_time);

    return std::fabs(next - target) < 0.0001f ? target : next;
}

} // namespace manotete::engine::core
