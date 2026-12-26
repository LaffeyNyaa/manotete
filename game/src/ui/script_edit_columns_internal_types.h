#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui::script_edit {
/// The label and dropdown boxes of one props row.
struct props_row {
    engine::ui::rect label;
    engine::ui::rect box;
};

/// Top margin of the props block, shared with the column that places it.
inline constexpr float props_margin_top = 6.0F;
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_INTERNAL_TYPES_H
