#ifndef MANO_GAME_UI_NEW_GAME_MAP_PANEL_H
#define MANO_GAME_UI_NEW_GAME_MAP_PANEL_H

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;

/// Draws the tiled map cards and updates the selected map on click.
void mano_new_game_map_panel_draw(const mano_frame_t *frame,
                                  const mano_game_t *game, mano_rect_t panel,
                                  bool assets_ready, float opacity);

#endif // MANO_GAME_UI_NEW_GAME_MAP_PANEL_H
