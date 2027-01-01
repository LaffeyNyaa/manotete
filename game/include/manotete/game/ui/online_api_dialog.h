#ifndef MANO_GAME_UI_ONLINE_API_DIALOG_H
#define MANO_GAME_UI_ONLINE_API_DIALOG_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/online_api_dialog_types.h"

typedef struct mano_game mano_game_t;

#define MANO_ONLINE_API_NEW_GAME_VOICES_SCREEN "new-game-online"
#define MANO_ONLINE_API_SCRIPT_EDITOR_VOICES_SCREEN "script-editor-online"

/// Initializes the owned fields of `state`.
void mano_online_api_state_init(mano_online_api_state_t *state);

/// Releases the owned fields of `state` without freeing `state` itself.
void mano_online_api_state_destroy(mano_online_api_state_t *state);

/// @return True when any dialog of `state` still draws, fade out included.
bool mano_online_api_is_open(const mano_online_api_state_t *state);

/// @return True when a dropdown of the configuration modal of `dialog` is open.
bool mano_online_api_dropdown_open(const mano_online_api_state_t *state,
                                   mano_online_config_dialog_t dialog);

/// Whether the stage's online switch reads as on.
bool mano_online_api_online_checked(const mano_game_t *game,
                                    mano_online_config_dialog_t dialog);

/// Whether the stage has a local backend to choose at all.
bool mano_online_api_online_switch_enabled(const mano_game_t *game,
                                           mano_online_config_dialog_t dialog);

/// Closes the topmost dialog of `state`, a dropdown first, then the delete
/// confirmation, the cloned voice modal and a configuration modal.
void mano_online_api_close(mano_online_api_state_t *state);

/// Marks queued voice operations unwanted and drops all dialogs at once.
void mano_online_api_cancel(const mano_online_api_state_t *state);

/// Closes the dropdowns of the configuration modal of `dialog`.
void mano_online_api_close_dropdowns(const mano_online_api_state_t *state,
                                     mano_online_config_dialog_t dialog);

#endif // MANO_GAME_UI_ONLINE_API_DIALOG_H
