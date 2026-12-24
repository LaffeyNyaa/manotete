#ifndef MANOTETE_GAME_UI_LOBBY_LIST_H
#define MANOTETE_GAME_UI_LOBBY_LIST_H

#include "manotete/game/ui/state.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
/// Whether the add or delete dialog is open or still fading, so the page behind
/// it must not take input.
bool server_dialogs_open(const join_state &view);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_LIST_H
