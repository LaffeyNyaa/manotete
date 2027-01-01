#ifndef MANO_GAME_UI_RECORDING_MANAGER_LIST_H
#define MANO_GAME_UI_RECORDING_MANAGER_LIST_H

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/recording_manager_shared.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_lobby_host mano_lobby_host_t;
typedef struct mano_recording_manager_state mano_recording_manager_state_t;

/// Draws the library list column and the foldable action band beneath it.
void mano_lobby_host_draw_list_column(const mano_lobby_host_t *host,
                                      const mano_frame_t *frame,
                                      mano_recording_manager_state_t *state,
                                      const mano_column_boxes_t *boxes);

#endif // MANO_GAME_UI_RECORDING_MANAGER_LIST_H
