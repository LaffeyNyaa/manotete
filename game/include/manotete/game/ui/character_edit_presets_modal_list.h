#ifndef MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_LIST_H
#define MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_LIST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Draws the Add and Delete buttons and the scrolling preset name list.
/// @param has_pressed Set true when a name row was pressed.
/// @param pressed_index Receives the pressed row index.
void mano_character_edit_draw_preset_names(
    const mano_game_t *game, const mano_frame_t *frame, mano_character_t *entry,
    const mano_character_state_t *view, mano_rect_t content, float body_bottom,
    bool ready, float alpha, bool *has_pressed, size_t *pressed_index);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_LIST_H
