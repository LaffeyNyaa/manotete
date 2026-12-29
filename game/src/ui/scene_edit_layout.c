#include "manotete/game/ui/scene_edit_layout.h"

#include <math.h>

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

mano_scene_edit_panel_boxes_t
mano_scene_edit_layout_measure_panel(const mano_frame_t *frame) {
    const mano_rect_t panel =
        mano_screen_page_body(frame, MANO_SCENE_EDIT_BODY_TOP_GAP);

    const mano_rect_t inner = mano_rect_inset_uniform(panel, MANO_THEME_STROKE);
    const float content_x = inner.x + MANO_SCENE_EDIT_PANEL_PADDING;

    return (mano_scene_edit_panel_boxes_t){
        .panel = panel,
        .inner = inner,
        .scroll =
            {
                .x = content_x,
                .y = inner.y - 2.0F,
                .w = mano_rect_right(inner) - content_x,
                .h = inner.h + 1.0F,
            },

        .content_x = content_x,
        .content_w = inner.w - (MANO_SCENE_EDIT_PANEL_PADDING * 2.0F),
        .content_top = inner.y + MANO_SCENE_EDIT_PANEL_PADDING,
    };
}

mano_scene_edit_form_rows_t mano_scene_edit_layout_measure_rows(void) {
    const float section =
        MANO_FORM_SECTION_HEIGHT +
        fmaxf(MANO_SCENE_EDIT_SECTION_AFTER, MANO_FORM_ROW_GAP);

    const float preview_box_height =
        MANO_SCENE_EDIT_PREVIEW_HEIGHT + (MANO_THEME_STROKE * 2.0F);

    mano_scene_edit_form_rows_t rows = {0};
    rows.name = MANO_FORM_ROW_GAP;

    rows.image_section =
        rows.name + MANO_ROW_HEIGHT + MANO_SCENE_EDIT_SECTION_GAP;

    rows.preview = rows.image_section + section;
    rows.import = rows.preview + preview_box_height + MANO_FORM_ROW_GAP;

    rows.position_section = rows.import + MANO_SCENE_EDIT_IMPORT_HEIGHT +
                            MANO_SCENE_EDIT_SECTION_GAP;

    rows.x = rows.position_section + section;
    rows.y = rows.x + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;
    rows.z = rows.y + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;
    rows.yaw = rows.z + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;
    rows.music = rows.yaw + MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

    rows.reverb_section =
        rows.music + MANO_ROW_HEIGHT + MANO_SCENE_EDIT_SECTION_GAP;

    rows.echo = rows.reverb_section + section;

    rows.adjacent_section =
        rows.echo + MANO_ROW_HEIGHT + MANO_SCENE_EDIT_SECTION_GAP;

    return rows;
}
