#ifndef MANOTETE_ENGINE_UI_TYPES_H
#define MANOTETE_ENGINE_UI_TYPES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace manotete::engine::ui {
struct point {
    float x = 0.0F;
    float y = 0.0F;
};

/// The four edges a box is narrowed by, bundled so a call cannot swap the
/// horizontal and vertical amounts by argument order.
struct edge_insets {
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;
};

struct rect {
    float x = 0.0F;
    float y = 0.0F;
    float w = 0.0F;
    float h = 0.0F;

    [[nodiscard]] float right() const { return x + w; }

    [[nodiscard]] float bottom() const { return y + h; }

    [[nodiscard]] float center_x() const { return x + (w * 0.5F); }

    [[nodiscard]] float center_y() const { return y + (h * 0.5F); }

    [[nodiscard]] bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    [[nodiscard]] bool contains(const point &at) const {
        return contains(at.x, at.y);
    }

    [[nodiscard]] bool empty() const { return w <= 0.0F || h <= 0.0F; }

    [[nodiscard]] rect inset(float amount) const {
        return {
            .x = x + amount,
            .y = y + amount,
            .w = w - (amount * 2.0F),
            .h = h - (amount * 2.0F),
        };
    }

    [[nodiscard]] rect inset(const edge_insets &amounts) const {
        return {
            .x = x + amounts.left,
            .y = y + amounts.top,
            .w = w - amounts.left - amounts.right,
            .h = h - amounts.top - amounts.bottom,
        };
    }

    /// Compatibility overload for callers that still spell the four edges out;
    /// forwards to the bundled form.
    [[nodiscard]] rect inset(float left, float top, float right_amount,
                             float bottom_amount) const {
        return inset(edge_insets{
            .left = left,
            .top = top,
            .right = right_amount,
            .bottom = bottom_amount,
        });
    }

    [[nodiscard]] rect offset(float dx, float dy) const {
        return {.x = x + dx, .y = y + dy, .w = w, .h = h};
    }

    [[nodiscard]] rect intersect(const rect &other) const {
        const float left = x > other.x ? x : other.x;
        const float top = y > other.y ? y : other.y;

        const float right_value =
            right() < other.right() ? right() : other.right();

        const float bottom_value =
            bottom() < other.bottom() ? bottom() : other.bottom();

        return {
            .x = left,
            .y = top,
            .w = right_value - left,
            .h = bottom_value - top,
        };
    }
};

/// A frame's logical extent in dp, the unit the toolkit lays out in; a pair of
/// bare ints would let width and height reach a resize in the wrong order.
struct dp_extent {
    int width = 0;
    int height = 0;
};

/// A frame's extent in back-buffer pixels; kept apart from dp so the two never
/// land in the same argument list by accident.
struct pixel_extent {
    int width = 0;
    int height = 0;
};

/// A straight alpha color; only straight colors are stored, uploads
/// premultiply.
struct color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    /// The arithmetic below cannot throw, which lets the theme's namespace
    /// scope colour constants initialise without a throwing path.
    [[nodiscard]] color with_alpha(std::uint8_t alpha) const noexcept {
        return {.r = r, .g = g, .b = b, .a = alpha};
    }

    [[nodiscard]] color scaled_alpha(float factor) const noexcept {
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
};

color rgb(std::uint32_t value, std::uint8_t alpha = 255) noexcept;

/// Interpolates two colors in straight alpha space.
color mix(const color &from, const color &to, float t) noexcept;

enum class text_align : std::uint8_t { Left, Center, Right };

/// Which face of the system font family a run is drawn with.
enum class font_face : std::uint8_t { Body, Title };

/// How a run of text is painted inside its box.
struct text_style {
    int size = 18;
    font_face face = font_face::Body;
    color tint{.r = 237, .g = 237, .b = 242, .a = 255};
    text_align align = text_align::Left;
    bool wrap = false;
    bool ellipsis = false;
    float line_gap = 0.0F;

    /// Line box height in dp; zero derives it from the font size.
    float line_height = 0.0F;

    bool center_vertical = false;

    /// Code points already revealed by a typewriter effect; the fractional
    /// part fades the newest glyph in, and a negative value shows all.
    float reveal = -1.0F;
};

/// The style the toolkit's rows share: size and tint are the usual decisions,
/// and the line box follows the font size unless the caller overrides it.
text_style make_text_style(int size, const color &tint,
                           text_align align = text_align::Left,
                           float line_height = 0.0F,
                           font_face face = font_face::Body) noexcept;

/// An aggregate so every corner radius is spelled at the call site; the struct
/// keeps no converting constructor, and the uniform case comes from a factory
/// instead.
struct corners {
    float top_left = 0.0F;
    float top_right = 0.0F;
    float bottom_right = 0.0F;
    float bottom_left = 0.0F;
};

/// The radius of a box rounded the same on all four corners; spelled out at
/// each call rather than through a one-argument constructor, which would let
/// any scalar convert into a radius by mistake.
corners uniform_corners(float value) noexcept;

/// Texture sampling inside a box.
struct image_style {
    color tint{.r = 255, .g = 255, .b = 255, .a = 255};
    corners radius{};

    /// Crop the source so it fills the box instead of stretching it.
    bool cover = true;
};

/// Identifies one interactive widget across frames.
using widget_id = std::uint64_t;

/// Hashes a stable widget name, such as "settings-tab-video".
widget_id widget_key(std::string_view name);

widget_id widget_key(std::string_view name, std::size_t index);

/// The two halves of a list-scoped widget name: the shared prefix and the text
/// that tells one entry from another. Bundled because both are borrowed text,
/// so a swap hashes a name no widget owns, which quietly detaches that row's
/// hover, focus and scroll state instead of failing.
struct widget_suffix {
    std::string_view prefix;
    std::string_view suffix;
};

/// Builds a stable widget name from a prefix and a text suffix, such as a row's
/// script name, so the widget state follows the entry instead of its position
/// in the list.
widget_id widget_key(widget_suffix key);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_TYPES_H
