#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_view.h"

namespace manotete::game::ui {
void lobby_host::draw_new() const { new_game_view::draw(owner()); }
} // namespace manotete::game::ui
