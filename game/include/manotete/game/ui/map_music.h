#ifndef MANO_GAME_UI_MAP_MUSIC_H
#define MANO_GAME_UI_MAP_MUSIC_H

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map_state mano_map_state_t;

/// Draws the map music management modal over the current map.
void mano_map_music_draw_modal(const mano_game_t *game,
                               const mano_frame_t *frame,
                               const mano_map_state_t *view);

#endif // MANO_GAME_UI_MAP_MUSIC_H
