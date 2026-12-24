#include "manotete/engine/core/anim.h"

#include <cmath>

namespace manotete::engine::core {
namespace {
/// A critically damped spring only approaches its target asymptotically, so an
/// animation would never settle on the exact value that other code compares
/// against; below these two thresholds distance and speed read as rest.
constexpr float settle_distance = 0.0005F;

constexpr float settle_velocity = 0.005F;
} // namespace

float approach(float current, const glide &goal, float delta_time) {
    const float step = delta_time * goal.speed;
    const float target = goal.target;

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

float ease(float current, const ease_motion &motion) {
    const float target = motion.target;

    if (motion.delta_time <= 0.0F) {
        return current;
    }

    const float next = target + ((current - target) *
                                 std::exp(-motion.rate * motion.delta_time));

    return std::fabs(next - target) < 0.0001F ? target : next;
}

float anim::spring_step(float &value, float &velocity, float target,
                        const spring_timing &timing) {
    const float delta_time = timing.delta_time;
    const float omega = timing.omega;
    const float offset = value - target;
    const float decay = std::exp(-omega * delta_time);

    const float impulse = (velocity + (omega * offset)) * delta_time;

    value = target + ((offset + impulse) * decay);
    velocity = (velocity - (omega * impulse)) * decay;

    if (std::fabs(value - target) < settle_distance &&
        std::fabs(velocity) < settle_velocity) {
        value = target;
        velocity = 0.0F;
    }

    return value;
}
} // namespace manotete::engine::core
