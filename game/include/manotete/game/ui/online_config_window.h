#ifndef MANO_GAME_UI_ONLINE_CONFIG_WINDOW_H
#define MANO_GAME_UI_ONLINE_CONFIG_WINDOW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_online_api_state mano_online_api_state_t;

/// Draws the online configuration popup of `dialog` over the page beneath it.
void mano_online_config_window_draw_popup(
    const mano_frame_t *frame, const mano_game_t *game,
    const mano_online_api_state_t *state, mano_online_config_dialog_t dialog,
    const char *screen, size_t screen_size, float height, bool tts);

#endif // MANO_GAME_UI_ONLINE_CONFIG_WINDOW_H
