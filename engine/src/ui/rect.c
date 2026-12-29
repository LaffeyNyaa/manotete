#include "manotete/engine/ui/rect.h"

float mano_rect_right(mano_rect_t value) { return value.x + value.w; }

float mano_rect_bottom(mano_rect_t value) { return value.y + value.h; }

float mano_rect_center_x(mano_rect_t value) {
    return value.x + (value.w * 0.5F);
}

float mano_rect_center_y(mano_rect_t value) {
    return value.y + (value.h * 0.5F);
}

bool mano_rect_contains(mano_rect_t value, float px, float py) {
    return px >= value.x && px < value.x + value.w && py >= value.y &&
           py < value.y + value.h;
}

bool mano_rect_contains_point(mano_rect_t value, mano_point_t at) {
    return mano_rect_contains(value, at.x, at.y);
}

bool mano_rect_empty(mano_rect_t value) {
    return value.w <= 0.0F || value.h <= 0.0F;
}

mano_rect_t mano_rect_inset(mano_rect_t value, mano_edge_insets_t amounts) {
    const mano_rect_t result = {
        value.x + amounts.left,
        value.y + amounts.top,
        value.w - amounts.left - amounts.right,
        value.h - amounts.top - amounts.bottom,
    };

    return result;
}

mano_rect_t mano_rect_inset_uniform(mano_rect_t value, float amount) {
    const mano_edge_insets_t edges = {amount, amount, amount, amount};
    return mano_rect_inset(value, edges);
}

mano_rect_t mano_rect_offset(mano_rect_t value, float dx, float dy) {
    const mano_rect_t result = {
        value.x + dx,
        value.y + dy,
        value.w,
        value.h,
    };

    return result;
}

mano_rect_t mano_rect_intersect(mano_rect_t value, mano_rect_t other) {
    const float left = value.x > other.x ? value.x : other.x;
    const float top = value.y > other.y ? value.y : other.y;

    const float value_right = mano_rect_right(value);
    const float other_right = mano_rect_right(other);
    const float right = value_right < other_right ? value_right : other_right;

    const float value_bottom = mano_rect_bottom(value);
    const float other_bottom = mano_rect_bottom(other);

    const float bottom =
        value_bottom < other_bottom ? value_bottom : other_bottom;

    const mano_rect_t result = {
        left,
        top,
        right - left,
        bottom - top,
    };

    return result;
}

mano_rect_t mano_rect_take_top(mano_rect_t *area, float height) {
    const float taken = height < area->h ? height : area->h;

    const mano_rect_t strip = {area->x, area->y, area->w, taken};

    area->y += taken;
    area->h -= taken;

    return strip;
}

mano_rect_t mano_rect_take_left(mano_rect_t *area, float width) {
    const float taken = width < area->w ? width : area->w;

    const mano_rect_t strip = {area->x, area->y, taken, area->h};

    area->x += taken;
    area->w -= taken;

    return strip;
}
