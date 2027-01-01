#ifndef MANO_GAME_UI_SCRIPT_FLOW_H
#define MANO_GAME_UI_SCRIPT_FLOW_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mano_game mano_game_t;

/// Leaves the main menu for the script list, creating the view on first use.
void mano_script_enter_list(const mano_game_t *game);

/// Opens one script from the list, or a new one when the index is out of range.
void mano_script_enter_edit(const mano_game_t *game, size_t index);

/// Handles Esc inside the script screens; returns true when consumed.
bool mano_script_escape(const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_FLOW_H
