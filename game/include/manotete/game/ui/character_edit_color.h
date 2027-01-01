#ifndef MANO_GAME_UI_CHARACTER_EDIT_COLOR_H
#define MANO_GAME_UI_CHARACTER_EDIT_COLOR_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

typedef struct mano_character mano_character_t;
typedef struct mano_character_state mano_character_state_t;
typedef struct mano_game mano_game_t;

/// Draws the three RGB channel fields and commits valid values to the store.
void mano_character_edit_draw_color_channels(const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             const mano_character_state_t *view,
                                             mano_character_t *entry,
                                             mano_rect_t control, float top);

#endif // MANO_GAME_UI_CHARACTER_EDIT_COLOR_H
