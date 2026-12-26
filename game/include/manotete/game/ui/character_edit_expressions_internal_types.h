#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_INTERNAL_TYPES_H

#include "manotete/game/ui/modal_metrics.h"

namespace manotete::game::ui {
/// Height of the sprite preview box above the modal's controls.
inline constexpr float expression_preview_height = 220.0F;

/// Width of the expression modal, fixed so its sprite preview keeps one ratio.
inline constexpr float expression_panel_width = 460.0F;

/// Pure measurements of the expression modal, shared by its draw passes.
struct expression_modal_layout {
    float message_line = 0.0F;
    float alpha = 0.0F;
    modal_list_layout list;
};

/// The name row and preview anchor of the expression editor, bundled so the
/// two adjacent floats cannot trade places at a call site.
struct name_preview_row {
    float track_width;
    float row_top;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_INTERNAL_TYPES_H
