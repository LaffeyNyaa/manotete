#include "manotete/engine/ui/types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/engine/core/hash.h"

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

text_style make_text_style(int size, const color &tint, text_align align,
                           float line_height, font_face face) noexcept {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;
    style.face = face;

    return style;
}

corners uniform_corners(float value) noexcept {
    return {
        .top_left = value,
        .top_right = value,
        .bottom_right = value,
        .bottom_left = value,
    };
}

widget_id widget_key(std::string_view name) { return core::fnv1a(name); }

widget_id widget_key(std::string_view name, std::size_t index) {
    const std::string suffix = "#" + std::to_string(index);
    const std::uint64_t seed = core::fnv1a(std::string_view{suffix});
    return core::fnv1a(name, seed);
}

widget_id widget_key(widget_suffix key) {
    return core::fnv1a(key.prefix, core::fnv1a(key.suffix));
}
} // namespace manotete::engine::ui
