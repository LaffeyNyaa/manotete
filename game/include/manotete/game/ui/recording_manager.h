#ifndef MANO_GAME_UI_RECORDING_MANAGER_H
#define MANO_GAME_UI_RECORDING_MANAGER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/recording_manager_types.h"

/// Matches the menu background subtitle transition so selection changes feel
/// like the rest of the UI.
#define MANO_RECORDING_DETAIL_FADE_IN_SECONDS 0.25F

#define MANO_RECORDING_DETAIL_FADE_OUT_SECONDS 0.3F

/// Initializes `state` with its fade speeds and empty texts.
void mano_recording_manager_state_init(mano_recording_manager_state_t *state);

/// Releases owned texts of `state` without freeing the state itself.
void mano_recording_manager_state_destroy(
    mano_recording_manager_state_t *state);

#endif // MANO_GAME_UI_RECORDING_MANAGER_H
