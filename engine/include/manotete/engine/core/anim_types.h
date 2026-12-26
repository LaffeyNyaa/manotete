#ifndef MANOTETE_ENGINE_CORE_ANIM_TYPES_H
#define MANOTETE_ENGINE_CORE_ANIM_TYPES_H

namespace manotete::engine::core {
/// The destination and the rate of one constant-speed move, handed to
/// `approach` as a single value so a speed can never land in a target's
/// slot.
struct glide {
    float target = 0.0F;
    float speed = 0.0F;
};

/// The target, frame step and rate of one exponential ease, bundled because
/// three adjacent floats let a frame step land in the rate's slot.
struct ease_motion {
    float target = 0.0F;
    float delta_time = 0.0F;
    float rate = 0.0F;
};

/// The frame step of one spring: the elapsed seconds and the undamped angular
/// frequency. Bundled because both are floats, so a swapped pair would
/// silently retune the curve instead of failing to compile.
struct spring_timing {
    float delta_time = 0.0F;
    float omega = 0.0F;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_ANIM_TYPES_H
