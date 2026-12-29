#ifndef MANO_GAME_UI_MAP_EDIT_LAYOUT_H
#define MANO_GAME_UI_MAP_EDIT_LAYOUT_H

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"

#define MANO_MAP_FLOOR_LEFT 8.0F
#define MANO_MAP_FLOOR_TOP 8.0F
#define MANO_MAP_FLOOR_WIDTH 180.0F
#define MANO_MAP_FLOOR_RIGHT_GAP 8.0F
#define MANO_MAP_COORDINATES_TOP 8.0F
#define MANO_MAP_COORDINATES_RIGHT 12.0F
#define MANO_MAP_COORDINATES_HEIGHT 38.0F
#define MANO_MAP_COORDINATES_WIDTH 400.0F

/// Fixed boxes of the map editor split between its metadata column and canvas.
typedef struct mano_map_layout {
    mano_rect_t meta;
    mano_rect_t meta_scroll;
    mano_rect_t meta_content;
    mano_rect_t canvas;
    mano_rect_t canvas_inner;
    mano_rect_t canvas_hot;
} mano_map_layout_t;

/// World-to-screen transform of the map canvas.
typedef struct mano_canvas_camera {
    mano_rect_t origin;
    float pan_x;
    float pan_y;
    float ratio;
    float opacity;
} mano_canvas_camera_t;

/// @return The storey dropdown box, clamped to `canvas_inner`.
mano_rect_t mano_map_floor_overlay_box(mano_rect_t canvas_inner);

/// @return The coordinate readout box, clamped to `canvas_inner`.
mano_rect_t mano_map_coordinates_overlay_box(mano_rect_t canvas_inner);

/// Projects a world-space card corner to screen coordinates.
mano_point_t mano_map_camera_project(const mano_canvas_camera_t *camera,
                                     float x, float y);

/// Unprojects screen coordinates back to world space.
mano_point_t mano_map_camera_unproject(const mano_canvas_camera_t *camera,
                                       mano_point_t point);

#endif // MANO_GAME_UI_MAP_EDIT_LAYOUT_H
