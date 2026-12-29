#include "manotete/game/ui/fade.h"

#include <math.h>

bool mano_fade_settled(const mano_fade_t *fade) {
    return fade->current == fade->target;
}

void mano_fade_sync(mano_fade_t *fade, bool open) {
    fade->target = open ? 1.0F : 0.0F;
}

float mano_fade_alpha(const mano_fade_t *fade) {
    if (fade->current < 0.0F) {
        return 0.0F;
    }

    return fade->current > 1.0F ? 1.0F : fade->current;
}

bool mano_fade_visible(const mano_fade_t *fade) { return fade->current > 0.0F; }

bool mano_fade_alive(const mano_fade_t *fade) {
    return fade->target > 0.0F || fade->current > 0.0F;
}

bool mano_fade_revealed(const mano_fade_t *fade) {
    return fade->current >= 1.0F && fade->target >= 1.0F;
}

bool mano_fade_released(const mano_fade_t *fade) {
    return fade->target <= 0.0F && fade->current <= 0.0F;
}

void mano_fade_reset(mano_fade_t *fade) {
    fade->current = 0.0F;
    fade->target = 0.0F;
}

void mano_fade_advance(mano_fade_t *fade, float delta) {
    const float step = fade->speed * delta;

    if (fabsf(fade->target - fade->current) <= step) {
        fade->current = fade->target;
    } else {
        fade->current += fade->target > fade->current ? step : -step;
    }
}
