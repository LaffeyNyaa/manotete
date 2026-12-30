#ifndef MANO_GAME_UI_SCENE_EDIT_LAYOUT_TYPES_H
#define MANO_GAME_UI_SCENE_EDIT_LAYOUT_TYPES_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

/// Panel, inner and scroll boxes derived from the current viewport.
typedef struct mano_scene_edit_panel_boxes {
    mano_rect_t panel;
    mano_rect_t inner;
    mano_rect_t scroll;
    float content_x;
    float content_w;
    float content_top;
} mano_scene_edit_panel_boxes_t;

/// Vertical anchors of the scene form, measured from the scroll content top.
typedef struct mano_scene_edit_form_rows {
    float name;
    float image_section;
    float preview;
    float import;
    float position_section;
    float x;
    float y;
    float z;
    float yaw;
    float music;
    float reverb_section;
    float echo;
    float adjacent_section;
} mano_scene_edit_form_rows_t;

#endif // MANO_GAME_UI_SCENE_EDIT_LAYOUT_TYPES_H
