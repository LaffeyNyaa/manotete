#ifndef MANO_GAME_UI_SCRIPT_LIST_MODALS_H
#define MANO_GAME_UI_SCRIPT_LIST_MODALS_H

#include <stdbool.h>

typedef struct mano_script_state mano_script_state_t;

/// Resets the create dialog's fields and opens it.
void mano_script_list_modals_request_create(const mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_LIST_MODALS_H
