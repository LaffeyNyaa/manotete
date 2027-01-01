#ifndef MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_H
#define MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;

/// Draws the centered presets modal.
void mano_character_edit_draw_presets_modal(const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            float opacity, bool interactive);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_H
