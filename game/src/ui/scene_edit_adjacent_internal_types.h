#ifndef MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
using engine::ui::rect;

/// Vertical gap between two adjacency rows, shared by the panel and by the
/// slot boxes a drag paints.
inline constexpr float adjacent_gap = 8.0F;

/// Height of one adjacency row, shared by the panel and by the slot boxes a
/// drag paints.
inline constexpr float adjacent_height = 36.0F;

/// Width of the add-adjacent dialog.
inline constexpr float dialog_width = 460.0F;

/// Gap between the dialog's dropdown row and its footer.
inline constexpr float dialog_row_gap = 8.0F;

/// Gap above the dialog's footer buttons.
inline constexpr float dialog_footer_gap = 16.0F;

/// The margin the dialog keeps from every edge of the window, so a window
/// narrower than the dialog clamps its dropdown instead of pushing the footer
/// buttons off screen.
inline constexpr float dialog_margin = 12.0F;

/// Pure measurements of the adjacent list panel and its control boxes.
struct adjacent_panel_layout {
    float add_top = 0.0F;
    float remove_width = 0.0F;
    float name_width = 0.0F;
    float rows_top = 0.0F;
    rect add_box;
};

/// The eased hover and press shares every face of one adjacency row paints
/// with, so a state change interpolates instead of swapping colors.
struct adjacent_face {
    float name_hover = 0.0F;
    float name_press = 0.0F;
    float remove_hover = 0.0F;
    float remove_press = 0.0F;
};

/// What one adjacency row reported this frame.
struct adjacent_row_result {
    bool pressed = false;
    bool removed = false;
};

/// The column widths of one adjacency row; bundled because two adjacent floats
/// would pass silently in the wrong order.
struct adjacent_row_widths {
    float name = 0.0F;
    float remove = 0.0F;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_EDIT_ADJACENT_INTERNAL_TYPES_H
