#ifndef MANO_GAME_UI_ONLINE_VOICES_WINDOW_H
#define MANO_GAME_UI_ONLINE_VOICES_WINDOW_H

#include <stddef.h>

#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_online_api_state mano_online_api_state_t;

/// Draws the cloned-voices popup and its delete-all confirmation.
void mano_online_voices_window_draw_popup(const mano_frame_t *frame,
                                          const mano_game_t *game,
                                          const mano_online_api_state_t *state,
                                          const char *screen,
                                          size_t screen_size,
                                          float list_max_height);

#endif // MANO_GAME_UI_ONLINE_VOICES_WINDOW_H
