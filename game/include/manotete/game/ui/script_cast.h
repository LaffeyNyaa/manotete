#ifndef MANOTETE_GAME_UI_SCRIPT_CAST_H
#define MANOTETE_GAME_UI_SCRIPT_CAST_H

#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/core/game.h"

namespace manotete::game::ui::script_cast {
/// One character a script editor's dropdown offers: the id a change stores and
/// the name it shows.
struct character_choice {
    std::string id;
    std::string name;
};
} // namespace manotete::game::ui::script_cast

#endif // MANOTETE_GAME_UI_SCRIPT_CAST_H
