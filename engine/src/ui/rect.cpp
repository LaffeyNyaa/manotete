#include "manotete/engine/ui/rect.h"

namespace manotete::engine::ui {
float rect::right() const noexcept { return x + w; }

float rect::bottom() const noexcept { return y + h; }

float rect::center_x() const noexcept { return x + (w * 0.5F); }

float rect::center_y() const noexcept { return y + (h * 0.5F); }

bool rect::contains(float px, float py) const noexcept {
    return px >= x && px < x + w && py >= y && py < y + h;
}

bool rect::contains(const point &at) const noexcept {
    return contains(at.x, at.y);
}

bool rect::empty() const noexcept { return w <= 0.0F || h <= 0.0F; }

rect rect::inset(float amount) const noexcept {
    return {
        .x = x + amount,
        .y = y + amount,
        .w = w - (amount * 2.0F),
        .h = h - (amount * 2.0F),
    };
}

rect rect::inset(const edge_insets &amounts) const noexcept {
    return {
        .x = x + amounts.left,
        .y = y + amounts.top,
        .w = w - amounts.left - amounts.right,
        .h = h - amounts.top - amounts.bottom,
    };
}

rect rect::inset(float left, float top, float right_amount,
                 float bottom_amount) const noexcept {
    return inset(edge_insets{
        .left = left,
        .top = top,
        .right = right_amount,
        .bottom = bottom_amount,
    });
}

rect rect::offset(float dx, float dy) const noexcept {
    return {.x = x + dx, .y = y + dy, .w = w, .h = h};
}

rect rect::intersect(const rect &other) const noexcept {
    const float left = x > other.x ? x : other.x;
    const float top = y > other.y ? y : other.y;

    const float right_value = right() < other.right() ? right() : other.right();

    const float bottom_value =
        bottom() < other.bottom() ? bottom() : other.bottom();

    return {
        .x = left,
        .y = top,
        .w = right_value - left,
        .h = bottom_value - top,
    };
}
} // namespace manotete::engine::ui
