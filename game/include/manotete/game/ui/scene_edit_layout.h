#ifndef MANOTETE_GAME_UI_SCENE_EDIT_LAYOUT_H
#define MANOTETE_GAME_UI_SCENE_EDIT_LAYOUT_H

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/scene_edit_adjacent.h"
#include "manotete/game/ui/scene_edit_form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
/// Pure layout measurements shared by the scene editor translation units.
struct scene_edit_layout {
    static constexpr float body_top_gap = 16.0F;
    static constexpr float panel_padding = 16.0F;
    static constexpr float preview_width = 384.0F;
    static constexpr float preview_height = 216.0F;
    static constexpr float preview_radius = 10.0F;
    static constexpr float import_height = 38.0F;
    static constexpr float section_gap = 20.0F;

    /// Panel, inner and scroll boxes derived from the current viewport.
    struct panel_boxes {
        rect panel;
        rect inner;
        rect scroll;
        float content_x = 0.0F;
        float content_w = 0.0F;
        float content_top = 0.0F;
    };

    /// Vertical anchors of the scene form, measured once from the scroll
    /// content top.
    struct form_rows {
        float name = 0.0F;
        float image_section = 0.0F;
        float preview = 0.0F;
        float import = 0.0F;
        float position_section = 0.0F;
        float x = 0.0F;
        float y = 0.0F;
        float z = 0.0F;
        float yaw = 0.0F;
        float music = 0.0F;
        float reverb_section = 0.0F;
        float echo = 0.0F;
        float adjacent_section = 0.0F;
    };

    /// Measures the panel and scroll geometry for one frame.
    /// @param frame Current UI frame providing the viewport metrics.
    /// @return Panel, inner, scroll and content bounds.
    static panel_boxes measure_panel(const frame &frame) {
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

    /// Measures the vertical anchor of every row in the scene form.
    /// @return Anchors relative to the scroll content origin.
    static form_rows measure_rows() {
        form_rows rows;
        rows.name = row_gap;
        rows.image_section = rows.name + engine::ui::row_height + section_gap;

        rows.preview = rows.image_section + section_height +
                       std::max(section_after, row_gap);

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

        rows.echo = rows.reverb_section + section_height +
                    std::max(section_after, row_gap);

        rows.adjacent_section =
            rows.echo + engine::ui::row_height + section_gap;

        return rows;
    }
};
} // namespace manotete::game::ui

#endif
