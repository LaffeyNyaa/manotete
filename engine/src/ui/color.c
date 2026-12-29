#include "manotete/engine/ui/color.h"

#include <math.h>

static uint8_t lerp_channel(uint8_t from, uint8_t to, float t) {
    const float start = (float)from;
    const float value = start + (((float)to - start) * t);

    if (value <= 0.0F) {
        return 0U;
    }

    if (value >= 255.0F) {
        return 255U;
    }

    return (uint8_t)lroundf(value);
}

mano_color_t mano_color_rgb(uint32_t value, uint8_t alpha) {
    const mano_color_t result = {
        (uint8_t)((value >> 16U) & 0xFFU),
        (uint8_t)((value >> 8U) & 0xFFU),
        (uint8_t)(value & 0xFFU),
        alpha,
    };

    return result;
}

mano_color_t mano_color_with_alpha(mano_color_t value, uint8_t alpha) {
    const mano_color_t result = {value.r, value.g, value.b, alpha};
    return result;
}

mano_color_t mano_color_scaled_alpha(mano_color_t value, float factor) {
    float alpha = (float)value.a * factor;

    if (alpha < 0.0F) {
        alpha = 0.0F;
    } else if (alpha > 255.0F) {
        alpha = 255.0F;
    }

    const mano_color_t result = {value.r, value.g, value.b, (uint8_t)alpha};

    return result;
}

mano_color_t mano_color_mix(mano_color_t from, mano_color_t to, float t) {
    float amount = t;

    if (amount < 0.0F) {
        amount = 0.0F;
    } else if (amount > 1.0F) {
        amount = 1.0F;
    }

    const mano_color_t result = {
        lerp_channel(from.r, to.r, amount),
        lerp_channel(from.g, to.g, amount),
        lerp_channel(from.b, to.b, amount),
        lerp_channel(from.a, to.a, amount),
    };

    return result;
}
