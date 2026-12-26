#ifndef MANOTETE_ENGINE_CORE_ANIM_H
#define MANOTETE_ENGINE_CORE_ANIM_H

#include "manotete/engine/core/anim_types.h"

namespace manotete::engine::core {
/// Moves a value toward a target at a constant speed without overshooting. The
/// frame step sits after the goal so the two loose floats never sit side by
/// side.
float approach(float current, const glide &goal, float delta_time);

/// Eases a value toward `motion.target` with a frame-rate-independent
/// exponential curve, so motion slows down smoothly as it settles.
float ease(float current, const ease_motion &motion);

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
