#ifndef MANO_GAME_UI_NEW_GAME_FOOTER_H
#define MANO_GAME_UI_NEW_GAME_FOOTER_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_new_game_state mano_new_game_state_t;

/// Drops both role windows at once so their fades never outlive the page.
void mano_new_game_footer_drop_role_modals(const mano_game_t *game,
                                           mano_new_game_state_t *state);

/// Draws the status hint and Start button; a click starts hosting.
void mano_new_game_footer_draw(const mano_frame_t *frame,
                               const mano_game_t *game, mano_rect_t footer,
                               bool map_selected, bool map_has_scenes,
                               bool ready);

#endif // MANO_GAME_UI_NEW_GAME_FOOTER_H
