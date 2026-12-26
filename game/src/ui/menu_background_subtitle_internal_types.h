#ifndef MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::ui {
/// The speaker and the line a subtitle shows; bundled because both are
/// borrowed text and swapping them would print the name in the body's place.
struct subtitle_line {
    std::string_view name;
    std::string_view text;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_BACKGROUND_SUBTITLE_INTERNAL_TYPES_H
