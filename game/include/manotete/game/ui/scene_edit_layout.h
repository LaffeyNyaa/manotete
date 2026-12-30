#ifndef MANO_GAME_UI_SCENE_EDIT_LAYOUT_H
#define MANO_GAME_UI_SCENE_EDIT_LAYOUT_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/scene_edit_layout_types.h"

/// Layout metrics shared by the scene editor translation units.
#define MANO_SCENE_EDIT_BODY_TOP_GAP 16.0F

#define MANO_SCENE_EDIT_PANEL_PADDING 16.0F

#define MANO_SCENE_EDIT_PREVIEW_WIDTH 384.0F

#define MANO_SCENE_EDIT_PREVIEW_HEIGHT 216.0F

#define MANO_SCENE_EDIT_PREVIEW_RADIUS 10.0F

#define MANO_SCENE_EDIT_IMPORT_HEIGHT 38.0F

#define MANO_SCENE_EDIT_SECTION_GAP 20.0F

#define MANO_SCENE_EDIT_SECTION_AFTER 6.0F

/// Measures the panel and scroll geometry for one frame.
mano_scene_edit_panel_boxes_t
mano_scene_edit_layout_measure_panel(const mano_frame_t *frame);

/// Measures the vertical anchor of every row in the scene form.
mano_scene_edit_form_rows_t mano_scene_edit_layout_measure_rows(void);

#endif // MANO_GAME_UI_SCENE_EDIT_LAYOUT_H
