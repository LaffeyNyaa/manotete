#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::ui {
/// The texts of one selectable script row, bundled so a name can never be
/// drawn in the status slot.
struct script_row_texts {
    std::string_view name;
    std::string_view status;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_LIST_ROW_INTERNAL_TYPES_H
