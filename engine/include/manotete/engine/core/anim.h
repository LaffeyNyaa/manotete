#pragma once

namespace manotete::engine::core {

/** Moves a value toward a target at a constant speed without overshooting. */
float approach(float current, float target, float delta_time, float speed);

/** Eases a value toward a target with a frame-rate-independent exponential
    curve, so motion slows down smoothly as it settles. */
float ease(float current, float target, float delta_time, float rate);

/** Advances a critically damped spring one frame and returns the new value.
    `omega` is the undamped angular frequency: one step follows the same curve
    at any frame rate, never overshoots, and snaps exactly onto the target once
    it is indistinguishable from rest. The state stays in the caller's own
    fields rather than in a struct here, because the callers keep the animated
    position and velocity as part of their existing data. */
float spring_step(float &value, float &velocity, float target, float delta_time,
                  float omega);

} // namespace manotete::engine::core
