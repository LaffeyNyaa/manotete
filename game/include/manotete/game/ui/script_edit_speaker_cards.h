#ifndef MANO_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H
#define MANO_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/script_cast.h"

#define MANO_SCRIPT_EDIT_LABEL_COLUMN 56.0F
#define MANO_SCRIPT_EDIT_ARROW_MARGIN_TIGHT 2.0F

/// The cache key of a character list that opens with `first`.
uint64_t mano_script_edit_character_list_key(
    const char *first, size_t first_size,
    const mano_script_character_choice_list_t *choices);

/// The character labels of a speaker card dropdown, starting with `first`.
mano_text_list_t mano_script_edit_character_list_options(
    const char *first, size_t first_size,
    const mano_script_character_choice_list_t *choices);

/// Height one speaker card occupies in the left column, including the gap
/// below it.
float mano_script_edit_actor_card_band_height(void);

/// Height the left column reserves below its scrolling content for the add
/// speaker button, so the button never scrolls.
float mano_script_edit_add_actor_band_height(void);

#endif // MANO_GAME_UI_SCRIPT_EDIT_SPEAKER_CARDS_H
