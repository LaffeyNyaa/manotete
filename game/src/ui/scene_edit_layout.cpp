#include "manotete/game/ui/scene_edit_layout.h"

#include <algorithm>

#include "manotete/game/ui/form.h"

namespace manotete::game::ui {
scene_edit_layout::panel_boxes
scene_edit_layout::measure_panel(const frame &frame) {
    panel_boxes layout;
    layout.panel = page_body(frame, body_top_gap);
    layout.inner = layout.panel.inset(engine::ui::theme::stroke);
    layout.content_x = layout.inner.x + panel_padding;
    layout.content_w = layout.inner.w - (panel_padding * 2.0F);
    layout.content_top = layout.inner.y + panel_padding;

    layout.scroll = {
        .x = layout.content_x,
        .y = layout.inner.y - 2.0F,
        .w = layout.inner.right() - layout.content_x,
        .h = layout.inner.h + 1.0F,
    };

    return layout;
}

scene_edit_layout::form_rows scene_edit_layout::measure_rows() {
    form_rows rows;
    rows.name = row_gap;
    rows.image_section = rows.name + engine::ui::row_height + section_gap;

    rows.preview =
        rows.image_section + section_height + std::max(section_after, row_gap);

    const float preview_box_height =
        preview_height + (engine::ui::theme::stroke * 2.0F);

    rows.import = rows.preview + preview_box_height + row_gap;
    rows.position_section = rows.import + import_height + section_gap;

    rows.x = rows.position_section + section_height +
             std::max(section_after, row_gap);

    rows.y = rows.x + engine::ui::row_height + row_gap;
    rows.z = rows.y + engine::ui::row_height + row_gap;
    rows.yaw = rows.z + engine::ui::row_height + row_gap;
    rows.music = rows.yaw + engine::ui::row_height + row_gap;
    rows.reverb_section = rows.music + engine::ui::row_height + section_gap;

    rows.echo =
        rows.reverb_section + section_height + std::max(section_after, row_gap);

    rows.adjacent_section = rows.echo + engine::ui::row_height + section_gap;

    return rows;
}
} // namespace manotete::game::ui
