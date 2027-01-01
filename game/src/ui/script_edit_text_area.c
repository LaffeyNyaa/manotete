#include "manotete/game/ui/script_edit_text_area.h"

#include <stddef.h>

#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_TEXT_AREA_CAPACITY 8192U

bool mano_script_edit_chrome_text_area(const mano_frame_t *frame,
                                       mano_widget_id_t id, mano_rect_t box,
                                       const mano_script_state_t *editor,
                                       bool enabled, float alpha) {
    const mano_text_input_result_t result = mano_text_area_widget_text_area(
        mano_frame_text_areas(frame), id, box,
        mano_script_state_line_text(editor), MANO_SCRIPT_TEXT_AREA_CAPACITY,
        enabled, alpha);

    return result.changed;
}
