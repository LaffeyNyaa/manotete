#ifndef MANOTETE_GAME_UI_NEW_GAME_ONLINE_H
#define MANOTETE_GAME_UI_NEW_GAME_ONLINE_H

#include "manotete/game/core/game.h"
#include "manotete/game/ui/new_game_online_types.h"
#include "manotete/game/ui/online_api_dialog.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
struct new_game_online_helpers {
    /// Drops the cloned voice and online API dialogs at once, for leaving the
    /// screen.
    static void close_online_voices(new_game_state &state);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ONLINE_H
