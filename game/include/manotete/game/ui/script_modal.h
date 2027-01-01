#ifndef MANO_GAME_UI_SCRIPT_MODAL_H
#define MANO_GAME_UI_SCRIPT_MODAL_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

typedef struct mano_script_state mano_script_state_t;

/// Closes the topmost confirmation, if one is open; reports whether it closed
/// one so an Escape handler knows the press was handled.
bool mano_script_close_dialogs(const mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_MODAL_H
