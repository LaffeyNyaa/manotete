#include "manotete/engine/ui/color.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace manotete::engine::ui {
namespace {
std::uint8_t lerp_channel(std::uint8_t from, std::uint8_t to,
                          float t) noexcept {
    const float value =
        static_cast<float>(from) +
        ((static_cast<float>(to) - static_cast<float>(from)) * t);

    if (value <= 0.0F) {
        return 0;
    }

    if (value >= 255.0F) {
        return 255;
    }

    return static_cast<std::uint8_t>(std::lround(value));
}
} // namespace

color color::with_alpha(std::uint8_t alpha) const noexcept {
    return {.r = r, .g = g, .b = b, .a = alpha};
}

color color::scaled_alpha(float factor) const noexcept {
    float value = static_cast<float>(a) * factor;

    if (value < 0.0F) {
        value = 0.0F;
    } else if (value > 255.0F) {
        value = 255.0F;
    }

    return {
        .r = r,
        .g = g,
        .b = b,
        .a = static_cast<std::uint8_t>(value),
    };
}

color rgb(std::uint32_t value, std::uint8_t alpha) noexcept {
    return {
        .r = static_cast<std::uint8_t>((value >> 16U) & 0xFFU),
        .g = static_cast<std::uint8_t>((value >> 8U) & 0xFFU),
        .b = static_cast<std::uint8_t>(value & 0xFFU),
        .a = alpha,
    };
}

color mix(const color &from, const color &to, float t) noexcept {
    const float amount = std::clamp(t, 0.0F, 1.0F);

    return {
        .r = lerp_channel(from.r, to.r, amount),
        .g = lerp_channel(from.g, to.g, amount),
        .b = lerp_channel(from.b, to.b, amount),
        .a = lerp_channel(from.a, to.a, amount),
    };
}
} // namespace manotete::engine::ui
