#ifndef MANOTETE_ENGINE_UI_COLOR_H
#define MANOTETE_ENGINE_UI_COLOR_H

#include <cstdint>

namespace manotete::engine::ui {
/// A straight alpha color; only straight colors are stored, uploads
/// premultiply.
struct color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    /// The arithmetic below cannot throw, which lets the theme's namespace
    /// scope colour constants initialise without a throwing path.
    /// @param alpha Replacement alpha channel.
    /// @return A copy with the given alpha.
    [[nodiscard]] color with_alpha(std::uint8_t alpha) const noexcept;

    /// @param factor Opacity multiplier, clamped to the channel range.
    /// @return A copy with its alpha scaled.
    [[nodiscard]] color scaled_alpha(float factor) const noexcept;
};

/// Builds a color from an 0xRRGGBB value and an alpha channel.
/// @param value Packed red, green and blue channels.
/// @param alpha Alpha channel.
/// @return The corresponding straight alpha color.
color rgb(std::uint32_t value, std::uint8_t alpha = 255) noexcept;

/// Interpolates two colors in straight alpha space.
/// @param from Starting color.
/// @param to Ending color.
/// @param t Interpolation factor, clamped to [0, 1].
/// @return The interpolated color.
color mix(const color &from, const color &to, float t) noexcept;
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_COLOR_H
