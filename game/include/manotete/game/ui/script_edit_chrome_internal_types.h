#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::game::ui::script_edit {
/// How many options a chrome dropdown holds and which one it shows; bundled so
/// the count and the selected index cannot trade places at a call site.
struct dropdown_selection {
    std::size_t count;
    int selected;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_CHROME_INTERNAL_TYPES_H
