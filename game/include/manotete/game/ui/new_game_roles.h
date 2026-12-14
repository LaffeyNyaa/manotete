#ifndef MANOTETE_GAME_UI_NEW_GAME_ROLES_H
#define MANOTETE_GAME_UI_NEW_GAME_ROLES_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** Drops the prepared host roles whose character has been deleted. */
void prune_missing_roles(core::state &game);

/** Opens the host role list, snapshotting the prepared roles so cancel can
    restore them. */
void open_role_modal(core::state &game, new_game_state &state);

/** Starts fading out the role add dialog; its state is released once the fade
    ends. */
void close_role_add_modal(new_game_state &state);

/** Draws the host role list modal while it is open or still fading out. */
void draw_role_modal(engine::ui::frame_state &frame, core::state &game,
                     new_game_state &state);

/** Draws the role add dialog above the role list while it is open or still
    fading out. */
void draw_role_add_modal(engine::ui::frame_state &frame, core::state &game,
                         new_game_state &state);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ROLES_H
