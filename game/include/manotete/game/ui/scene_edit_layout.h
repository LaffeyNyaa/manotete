#ifndef MANO_GAME_UI_SCENE_EDIT_LAYOUT_H
#define MANO_GAME_UI_SCENE_EDIT_LAYOUT_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

/// Layout metrics shared by the scene editor translation units.
#define MANO_SCENE_EDIT_BODY_TOP_GAP 16.0F
#define MANO_SCENE_EDIT_PANEL_PADDING 16.0F
#define MANO_SCENE_EDIT_PREVIEW_WIDTH 384.0F
#define MANO_SCENE_EDIT_PREVIEW_HEIGHT 216.0F
#define MANO_SCENE_EDIT_PREVIEW_RADIUS 10.0F
#define MANO_SCENE_EDIT_IMPORT_HEIGHT 38.0F
#define MANO_SCENE_EDIT_SECTION_GAP 20.0F
#define MANO_SCENE_EDIT_SECTION_AFTER 6.0F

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

/// Measures the panel and scroll geometry for one frame.
mano_scene_edit_panel_boxes_t
mano_scene_edit_layout_measure_panel(const mano_frame_t *frame);

/// Measures the vertical anchor of every row in the scene form.
mano_scene_edit_form_rows_t mano_scene_edit_layout_measure_rows(void);

#endif // MANO_GAME_UI_SCENE_EDIT_LAYOUT_H
