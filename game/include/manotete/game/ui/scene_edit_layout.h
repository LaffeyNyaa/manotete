#ifndef MANOTETE_GAME_UI_SCENE_EDIT_LAYOUT_H
#define MANOTETE_GAME_UI_SCENE_EDIT_LAYOUT_H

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
    static panel_boxes measure_panel(const frame &frame);

    /// Measures the vertical anchor of every row in the scene form.
    /// @return Anchors relative to the scroll content origin.
    static form_rows measure_rows();
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_EDIT_LAYOUT_H
