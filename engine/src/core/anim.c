#include "manotete/engine/core/anim.h"

#include <math.h>

#define SETTLE_DISTANCE 0.0005F
#define SETTLE_VELOCITY 0.005F

float mano_anim_approach(float current, mano_anim_glide_t goal,
                         float delta_time) {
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

float mano_anim_ease(float current, mano_anim_ease_motion_t motion) {
    const float target = motion.target;

    if (motion.delta_time <= 0.0F) {
        return current;
    }

    const float next =
        target + ((current - target) * expf(-motion.rate * motion.delta_time));

    return fabsf(next - target) < 0.0001F ? target : next;
}

float mano_anim_spring_step(float value, float *velocity, float target,
                            mano_anim_spring_timing_t timing) {
    const float delta_time = timing.delta_time;
    const float omega = timing.omega;
    const float offset = value - target;
    const float decay = expf(-omega * delta_time);
    const float impulse = (*velocity + (omega * offset)) * delta_time;

    value = target + ((offset + impulse) * decay);
    *velocity = (*velocity - (omega * impulse)) * decay;

    if (fabsf(value - target) < SETTLE_DISTANCE &&
        fabsf(*velocity) < SETTLE_VELOCITY) {
        value = target;
        *velocity = 0.0F;
    }

    return value;
}

float mano_anim_smoothstep(float progress) {
    const float t =
        progress < 0.0F ? 0.0F : (progress > 1.0F ? 1.0F : progress);
    return (t * t) * (3.0F - (2.0F * t));
}
