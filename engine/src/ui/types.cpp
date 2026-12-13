#include "manotete/engine/ui/types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "manotete/engine/core/hash.h"

namespace manotete::engine::ui {
namespace {
std::uint8_t lerp_channel(std::uint8_t from, std::uint8_t to,
                          float t) noexcept {
    const float value =
        static_cast<float>(from) +
        ((static_cast<float>(to) - static_cast<float>(from)) * t);

    if (value <= 0.0f) {
        return 0;
    }

    if (value >= 255.0f) {
        return 255;
    }

    return static_cast<std::uint8_t>(std::lround(value));
}
} // namespace

color rgb(std::uint32_t value, std::uint8_t alpha) noexcept {
    return {
        .r = static_cast<std::uint8_t>((value >> 16u) & 0xFFu),
        .g = static_cast<std::uint8_t>((value >> 8u) & 0xFFu),
        .b = static_cast<std::uint8_t>(value & 0xFFu),
        .a = alpha,
    };
}

color mix(const color &from, const color &to, float t) noexcept {
    const float amount = std::clamp(t, 0.0f, 1.0f);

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
    std::array<char, 24> suffix{};

    const int length =
        std::snprintf(suffix.data(), suffix.size(), "#%zu", index);

    const std::uint64_t seed =
        length > 0 ? core::fnv1a(std::string_view(
                         suffix.data(), static_cast<std::size_t>(length)))
                   : core::fnv1a_offset;

    return core::fnv1a(name, seed);
}

widget_id widget_key(std::string_view name, std::string_view suffix) {
    return core::fnv1a(name, core::fnv1a(suffix));
}
} // namespace manotete::engine::ui
