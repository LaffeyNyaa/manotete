#ifndef MANOTETE_GAME_UI_LOBBY_LIST_H
#define MANOTETE_GAME_UI_LOBBY_LIST_H

#include "manotete/game/ui/state.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/** Draws the saved-server list and its toolbar on the join screen; `opacity`
    fades the whole body with the view and `interactive` stays false until the
    view has settled. */
void draw_server_list(core::state &game, float opacity, bool interactive);

/** Whether the add or delete dialog is open or still fading, so the page behind
    it must not take input. */
bool server_dialogs_open(const join_state &view);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_LIST_H
