#ifndef MANO_GAME_UI_MAP_EDIT_LAYOUT_TYPES_H
#define MANO_GAME_UI_MAP_EDIT_LAYOUT_TYPES_H

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"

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

#endif // MANO_GAME_UI_MAP_EDIT_LAYOUT_TYPES_H
