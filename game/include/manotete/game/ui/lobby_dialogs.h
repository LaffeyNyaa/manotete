#ifndef MANOTETE_GAME_UI_LOBBY_DIALOGS_H
#define MANOTETE_GAME_UI_LOBBY_DIALOGS_H

#include "manotete/engine/ui/frame.h"

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/** Draws the dialog that adds a server address to the saved list; it blocks the
    page while it is open and takes no input until `interactive` and settled. */
void draw_server_add_dialog(core::state &game, engine::ui::frame_state &frame,
                            float opacity, bool interactive);

/** Draws the confirmation dialog that removes the chosen saved server. */
void draw_server_delete_dialog(core::state &game,
                               engine::ui::frame_state &frame, float opacity,
                               bool interactive);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_DIALOGS_H
