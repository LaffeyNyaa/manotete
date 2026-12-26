#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_BARS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_BARS_INTERNAL_TYPES_H

#include <array>

namespace manotete::game::ui::script_edit {
/// Pure horizontal measurements of one script edit bar row.
struct bar_row_layout {
    float nav_width = 0.0F;
    float readout_width = 0.0F;
    float x = 0.0F;
    std::array<float, 6> op_widths{};
};

/// Pure horizontal measurements of the top bar buttons and saved readout.
struct top_bar_layout {
    float saved_width = 0.0F;
    float saved_left = 0.0F;
    float preview_width = 0.0F;
    float stop_width = 0.0F;
    float buttons_left = 0.0F;
    bool export_supported = false;
    bool preview = false;
    bool export_ready = false;
    bool preview_scene_ready = false;
    bool preview_script_ready = false;
};

/// The three horizontal anchors the top bar layout measures against, bundled
/// so adjacent floats cannot trade places at a call site.
struct top_bar_geometry {
    float right_edge;
    float saved_width;
    float width;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_BARS_INTERNAL_TYPES_H
