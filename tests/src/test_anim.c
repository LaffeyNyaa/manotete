#include <math.h>

#include "manotete/engine/core/anim.h"
#include "manotete/tests/test_harness.h"

void mano_tests_anim_curves(void) {
    mano_anim_glide_t glide = {.target = 10.0F, .speed = 4.0F};

    MANO_CHECK(fabsf(mano_anim_approach(0.0F, glide, 1.0F) - 4.0F) < 0.0001F);

    MANO_CHECK(fabsf(mano_anim_approach(9.0F, glide, 1.0F) - 10.0F) < 0.0001F);

    mano_anim_ease_motion_t ease = {
        .target = 100.0F, .delta_time = 0.016F, .rate = 8.0F};

    MANO_CHECK(mano_anim_ease(0.0F, ease) > 0.0F);
    MANO_CHECK(mano_anim_ease(0.0F, ease) < 100.0F);

    float velocity = 0.0F;

    mano_anim_spring_timing_t timing = {.delta_time = 0.016F, .omega = 14.0F};

    float value = 0.0F;

    for (int index = 0; index < 600; ++index) {
        value = mano_anim_spring_step(value, &velocity, 1.0F, timing);
    }

    MANO_CHECK(fabsf(value - 1.0F) < 0.001F);
    MANO_CHECK(fabsf(velocity) < 0.001F);

    MANO_CHECK(fabsf(mano_anim_smoothstep(0.0F) - 0.0F) < 0.0001F);
    MANO_CHECK(fabsf(mano_anim_smoothstep(1.0F) - 1.0F) < 0.0001F);
    MANO_CHECK(fabsf(mano_anim_smoothstep(0.5F) - 0.5F) < 0.0001F);
    MANO_CHECK(fabsf(mano_anim_smoothstep(0.25F) - 0.15625F) < 0.0001F);
    MANO_CHECK(fabsf(mano_anim_smoothstep(-2.0F) - 0.0F) < 0.0001F);
    MANO_CHECK(fabsf(mano_anim_smoothstep(3.0F) - 1.0F) < 0.0001F);
}
