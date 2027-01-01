#ifndef MANO_ENGINE_CORE_ANIM_TYPES_H
#define MANO_ENGINE_CORE_ANIM_TYPES_H

/// Destination and speed of one constant-speed move.
typedef struct {
    float target;
    float speed;
} mano_anim_glide_t;

/// Target, frame step and rate of one exponential ease.
typedef struct {
    float target;
    float delta_time;
    float rate;
} mano_anim_ease_motion_t;

/// Elapsed seconds and undamped angular frequency of one spring step.
typedef struct {
    float delta_time;
    float omega;
} mano_anim_spring_timing_t;

#endif // MANO_ENGINE_CORE_ANIM_TYPES_H
