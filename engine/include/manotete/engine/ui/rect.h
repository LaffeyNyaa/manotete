#ifndef MANO_ENGINE_UI_RECT_H
#define MANO_ENGINE_UI_RECT_H

#include <stdbool.h>

/// A position in logical (dp) coordinates.
typedef struct mano_point {
    float x;
    float y;
} mano_point_t;

/// The four edges a box is narrowed by, bundled so a call cannot swap the
/// horizontal and vertical amounts by argument order.
typedef struct mano_edge_insets {
    float left;
    float top;
    float right;
    float bottom;
} mano_edge_insets_t;

/// An axis-aligned box in logical coordinates. Every helper below is pure
/// geometry, so a caller may chain them without tracking a mutation.
typedef struct mano_rect {
    float x;
    float y;
    float w;
    float h;
} mano_rect_t;

/// @return The x coordinate of the right edge.
float mano_rect_right(mano_rect_t value);

/// @return The y coordinate of the bottom edge.
float mano_rect_bottom(mano_rect_t value);

/// @return The x coordinate halfway across the box.
float mano_rect_center_x(mano_rect_t value);

/// @return The y coordinate halfway down the box.
float mano_rect_center_y(mano_rect_t value);

/// @return True when the point lies within the half-open box.
bool mano_rect_contains(mano_rect_t value, float px, float py);

/// @return True when the point lies within the half-open box.
bool mano_rect_contains_point(mano_rect_t value, mano_point_t at);

/// @return True when the box has no positive area.
bool mano_rect_empty(mano_rect_t value);

/// Shrinks each edge by its own amount.
/// @param amounts Edge-specific insets.
/// @return The narrowed box.
mano_rect_t mano_rect_inset(mano_rect_t value, mano_edge_insets_t amounts);

/// Shrinks every edge by the same amount.
/// @param amount Inset in logical units.
/// @return The narrowed box.
mano_rect_t mano_rect_inset_uniform(mano_rect_t value, float amount);

/// @param dx Horizontal shift.
/// @param dy Vertical shift.
/// @return The shifted box.
mano_rect_t mano_rect_offset(mano_rect_t value, float dx, float dy);

/// @param other Box to intersect with.
/// @return The overlapping box, which may be empty.
mano_rect_t mano_rect_intersect(mano_rect_t value, mano_rect_t other);

/// Takes the top strip off `area` and advances the remainder past it, so a
/// vertical layout stays readable. A `height` taller than `area` takes what is
/// left instead of producing a negative remainder.
/// @param area Box to take the strip from; advanced by the taken height.
/// @param height Height of the strip in dp.
/// @return The taken strip.
mano_rect_t mano_rect_take_top(mano_rect_t *area, float height);

/// Takes the left strip off `area` and advances the remainder past it. A
/// `width` wider than `area` takes what is left.
/// @param area Box to take the strip from; advanced by the taken width.
/// @param width Width of the strip in dp.
/// @return The taken strip.
mano_rect_t mano_rect_take_left(mano_rect_t *area, float width);

#endif // MANO_ENGINE_UI_RECT_H
