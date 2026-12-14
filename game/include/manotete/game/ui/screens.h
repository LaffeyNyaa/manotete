#ifndef MANOTETE_GAME_UI_SCREENS_H
#define MANOTETE_GAME_UI_SCREENS_H

#include "manotete/game/core/state.h"

namespace manotete::game::ui {
void draw_menu(core::state &game);
void draw_settings(core::state &game);
void draw_join(core::state &game);
void draw_new(core::state &game);
void draw_role_select(core::state &game);
void draw_loading(core::state &game);
void draw_character_list(core::state &game);
void draw_map_list(core::state &game);
void draw_character_edit(core::state &game);
void draw_map_edit(core::state &game);
void draw_scene_edit(core::state &game);
void draw_script_list(core::state &game);
void draw_script_edit(core::state &game);
void draw_play(core::state &game);

/** Draws the frame rate readout and the dialogs that sit above every screen,
    including the import progress and the shared error dialog. */
void draw_overlays(core::state &game);

/** Whether a blocking overlay owns the input, so the screen below takes none.
 */
bool overlay_blocking(const core::state &game);

/** Closes the term modal and discards the edits made since it opened. */
void close_terms_modal(core::state &game);

/** Closes the term modal and stores the edited character. */
void confirm_terms_modal(core::state &game);

/** Closes the host role list and discards the edits made since it opened. */
void cancel_role_modal(core::state &game);

/** Closes the host role list and keeps the edited list. */
void confirm_role_modal(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCREENS_H
