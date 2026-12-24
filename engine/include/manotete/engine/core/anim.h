#ifndef MANOTETE_ENGINE_CORE_ANIM_H
#define MANOTETE_ENGINE_CORE_ANIM_H

namespace manotete::engine::core {
/// The destination and the rate of one constant-speed move, handed to
/// `approach` as a single value so a speed can never land in a target's
/// slot.
struct glide {
    float target = 0.0F;
    float speed = 0.0F;
};

/// Moves a value toward a target at a constant speed without overshooting. The
/// frame step sits after the goal so the two loose floats never sit side by
/// side.
float approach(float current, const glide &goal, float delta_time);

/// The target, frame step and rate of one exponential ease, bundled because
/// three adjacent floats let a frame step land in the rate's slot.
struct ease_motion {
    float target = 0.0F;
    float delta_time = 0.0F;
    float rate = 0.0F;
};

/// Eases a value toward `motion.target` with a frame-rate-independent
/// exponential curve, so motion slows down smoothly as it settles.
float ease(float current, const ease_motion &motion);

/// The frame step of one spring: the elapsed seconds and the undamped angular
/// frequency. Bundled because both are floats, so a swapped pair would
/// silently retune the curve instead of failing to compile.
struct spring_timing {
    float delta_time = 0.0F;
    float omega = 0.0F;
};

class anim {
  public:
    /// Advances a critically damped spring one frame and returns the new value.
    /// `omega` is the undamped angular frequency: one step follows the same
    /// curve at any frame rate, never overshoots, and snaps exactly onto the
    /// target once it is indistinguishable from rest. The state stays in the
    /// caller's own fields rather than in a struct here, because the callers
    /// keep the animated position and velocity as part of their existing data.
    static float spring_step(float &value, float &velocity, float target,
                             const spring_timing &timing);
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_ANIM_H
