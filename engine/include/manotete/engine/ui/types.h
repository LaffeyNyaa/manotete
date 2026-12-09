#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::engine::ui {

/** A point in dp. */
struct point {
    float x = 0.0f;
    float y = 0.0f;
};

/** An axis-aligned rectangle in dp. */
struct rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    float right() const { return x + w; }

    float bottom() const { return y + h; }

    float center_x() const { return x + w * 0.5f; }

    float center_y() const { return y + h * 0.5f; }

    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    bool contains(const point &at) const { return contains(at.x, at.y); }

    bool empty() const { return w <= 0.0f || h <= 0.0f; }

    rect inset(float amount) const {
        return {x + amount, y + amount, w - amount * 2.0f, h - amount * 2.0f};
    }

    rect inset(float left, float top, float right_amount,
               float bottom_amount) const {
        return {x + left, y + top, w - left - right_amount,
                h - top - bottom_amount};
    }

    rect offset(float dx, float dy) const { return {x + dx, y + dy, w, h}; }

    rect intersect(const rect &other) const {
        const float left = x > other.x ? x : other.x;
        const float top = y > other.y ? y : other.y;

        const float right_value =
            right() < other.right() ? right() : other.right();

        const float bottom_value =
            bottom() < other.bottom() ? bottom() : other.bottom();

        return {left, top, right_value - left, bottom_value - top};
    }

    /** Splits off a horizontal band of the given height from the top. */
    rect take_top(float height) {
        const float used = height < h ? height : h;
        const rect band{x, y, w, used};
        y += used;
        h -= used;

        return band;
    }

    /** Splits off a vertical band of the given width from the left. */
    rect take_left(float width) {
        const float used = width < w ? width : w;
        const rect band{x, y, used, h};
        x += used;
        w -= used;

        return band;
    }
};

/** A straight alpha color; only straight colors are stored, uploads
 * premultiply. */
struct color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr color with_alpha(std::uint8_t alpha) const {
        return {r, g, b, alpha};
    }

    constexpr color scaled_alpha(float factor) const {
        const float value = static_cast<float>(a) * factor;

        const auto clamped =
            value < 0.0f ? 0.0f : (value > 255.0f ? 255.0f : value);

        return {r, g, b, static_cast<std::uint8_t>(clamped)};
    }
};

/** Builds a color from a 0xRRGGBB literal. */
constexpr color rgb(std::uint32_t value, std::uint8_t alpha = 255) {
    return {static_cast<std::uint8_t>((value >> 16) & 0xFFu),
            static_cast<std::uint8_t>((value >> 8) & 0xFFu),
            static_cast<std::uint8_t>(value & 0xFFu), alpha};
}

/** Interpolates two colors in straight alpha space. */
color mix(const color &from, const color &to, float t);

enum class text_align { Left, Center, Right };

/** Which face of the system font family a run is drawn with. */
enum class font_face { Body, Title };

/** How a run of text is painted inside its box. */
struct text_style {
    int size = 18;
    font_face face = font_face::Body;
    color tint{237, 237, 242, 255};
    text_align align = text_align::Left;
    bool wrap = false;
    bool ellipsis = false;
    float line_gap = 0.0f;

    /** Line box height in dp; zero derives it from the font size. */
    float line_height = 0.0f;

    /** Centers the whole block vertically inside its box. */
    bool center_vertical = false;

    /** Code points already revealed by a typewriter effect; the fractional
        part fades the newest glyph in, and a negative value shows all. */
    float reveal = -1.0f;
};

/** The style the toolkit's rows share: size and tint are the usual decisions,
    and the line box follows the font size unless the caller overrides it. */
inline text_style make_text_style(int size, const color &tint,
                                  text_align align = text_align::Left,
                                  float line_height = 0.0f,
                                  font_face face = font_face::Body) {
    text_style style;
    style.size = size;
    style.tint = tint;
    style.align = align;
    style.line_height = line_height;
    style.face = face;

    return style;
}

/** Corner radii of a rounded rectangle. */
struct corners {
    float top_left = 0.0f;
    float top_right = 0.0f;
    float bottom_right = 0.0f;
    float bottom_left = 0.0f;

    constexpr corners(float radius = 0.0f)
        : top_left(radius), top_right(radius), bottom_right(radius),
          bottom_left(radius) {}

    constexpr corners(float top_left_value, float top_right_value,
                      float bottom_right_value, float bottom_left_value)
        : top_left(top_left_value), top_right(top_right_value),
          bottom_right(bottom_right_value), bottom_left(bottom_left_value) {}
};

/** Texture sampling inside a box. */
struct image_style {
    color tint{255, 255, 255, 255};
    corners radius{};

    /** Crop the source so it fills the box instead of stretching it. */
    bool cover = true;
};

/** Identifies one interactive widget across frames. */
using widget_id = std::uint64_t;

/** Hashes a stable widget name, such as "settings-tab-video". */
widget_id widget_key(std::string_view name);

/** Builds a stable widget name from a prefix and an index. */
widget_id widget_key(std::string_view name, std::size_t index);

/** Builds a stable widget name from a prefix and a text suffix, such as a row's
    script name, so the widget state follows the entry instead of its position
    in the list. */
widget_id widget_key(std::string_view name, std::string_view suffix);

} // namespace manotete::engine::ui
