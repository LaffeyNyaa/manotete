#ifndef MANO_ENGINE_UI_RECT_TYPES_H
#define MANO_ENGINE_UI_RECT_TYPES_H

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

/// An axis-aligned box in logical coordinates. Every helper in `rect.h` is pure
/// geometry, so a caller may chain them without tracking a mutation.
typedef struct mano_rect {
    float x;
    float y;
    float w;
    float h;
} mano_rect_t;

#endif // MANO_ENGINE_UI_RECT_TYPES_H
