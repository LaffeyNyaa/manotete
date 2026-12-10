#include "manotete/engine/core/anim.h"

#include <cmath>

namespace manotete::engine::core {

namespace {

/** A critically damped spring only approaches its target asymptotically, so an
    animation would never settle on the exact value that other code compares
    against; below these two thresholds distance and speed read as rest. */
constexpr float settle_distance = 0.0005f;

constexpr float settle_velocity = 0.005f;

} // namespace

float approach(float current, float target, float delta_time, float speed) {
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

float ease(float current, float target, float delta_time, float rate) {
    if (delta_time <= 0.0f) {
        return current;
    }

    const float next =
        target + (current - target) * std::exp(-rate * delta_time);

    return std::fabs(next - target) < 0.0001f ? target : next;
}

float spring_step(float &value, float &velocity, float target, float delta_time,
                  float omega) {
    const float offset = value - target;
    const float decay = std::exp(-omega * delta_time);

    const float impulse = (velocity + omega * offset) * delta_time;

    value = target + (offset + impulse) * decay;
    velocity = (velocity - omega * impulse) * decay;

    if (std::fabs(value - target) < settle_distance &&
        std::fabs(velocity) < settle_velocity) {
        value = target;
        velocity = 0.0f;
    }

    return value;
}

} // namespace manotete::engine::core
