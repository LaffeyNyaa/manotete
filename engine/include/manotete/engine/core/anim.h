#ifndef MANO_ENGINE_CORE_ANIM_H
#define MANO_ENGINE_CORE_ANIM_H

#include "manotete/engine/core/anim_types.h"

/// Moves `current` toward the goal at a constant speed without overshooting.
float mano_anim_approach(float current, mano_anim_glide_t goal,
                         float delta_time);

/// Eases `current` toward the target with a frame-rate-independent exponential
/// curve.
float mano_anim_ease(float current, mano_anim_ease_motion_t motion);

/// Advances a critically damped spring one frame and returns the new value,
/// writing the updated velocity through `velocity`.
float mano_anim_spring_step(float value, float *velocity, float target,
                            mano_anim_spring_timing_t timing);

/// Smooth ease-in-out over `[0, 1]`, clamping input outside the range, so an
/// animation driven by a timer eases in and settles gently at both ends.
float mano_anim_smoothstep(float progress);

#endif // MANO_ENGINE_CORE_ANIM_H
