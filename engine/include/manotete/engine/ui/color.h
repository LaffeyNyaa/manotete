#ifndef MANO_ENGINE_UI_COLOR_H
#define MANO_ENGINE_UI_COLOR_H

#include <stdint.h>

/// A straight alpha color; only straight colors are stored, uploads
/// premultiply. The arithmetic below is pure, which is what lets the theme
/// hold its colours as plain constants.
typedef struct mano_color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} mano_color_t;

/// Builds a color from an 0xRRGGBB value and an alpha channel.
/// @param value Packed red, green and blue channels.
/// @param alpha Alpha channel.
/// @return The corresponding straight alpha color.
mano_color_t mano_color_rgb(uint32_t value, uint8_t alpha);

/// @param alpha Replacement alpha channel.
/// @return A copy with the given alpha.
mano_color_t mano_color_with_alpha(mano_color_t value, uint8_t alpha);

/// @param factor Opacity multiplier, clamped to the channel range.
/// @return A copy with its alpha scaled.
mano_color_t mano_color_scaled_alpha(mano_color_t value, float factor);

/// Interpolates two colors in straight alpha space.
/// @param from Starting color.
/// @param to Ending color.
/// @param t Interpolation factor, clamped to [0, 1].
/// @return The interpolated color.
mano_color_t mano_color_mix(mano_color_t from, mano_color_t to, float t);

#endif // MANO_ENGINE_UI_COLOR_H
