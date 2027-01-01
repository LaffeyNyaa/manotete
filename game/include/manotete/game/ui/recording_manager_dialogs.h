#ifndef MANO_GAME_UI_RECORDING_MANAGER_DIALOGS_H
#define MANO_GAME_UI_RECORDING_MANAGER_DIALOGS_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/recording_manager.h"

typedef struct mano_lobby_host mano_lobby_host_t;

/// Draws the rename dialog while it is open or still fading out.
void mano_lobby_host_draw_rename_dialog(const mano_lobby_host_t *host,
                                        const mano_frame_t *frame,
                                        mano_recording_manager_state_t *state);

/// Draws the delete confirmation dialog while it is open or still fading out.
void mano_lobby_host_draw_delete_dialog(const mano_lobby_host_t *host,
                                        const mano_frame_t *frame,
                                        mano_recording_manager_state_t *state);

#endif // MANO_GAME_UI_RECORDING_MANAGER_DIALOGS_H
