#ifndef MANO_GAME_UI_PLAY_STAGE_H
#define MANO_GAME_UI_PLAY_STAGE_H

#include <stdbool.h>

#include "manotete/game/ui/play_view_types.h"

/// Advances the staged script actors' fades and slides by `dt` seconds.
void mano_play_stage_advance_script_actors(const mano_play_stage_state_t *state,
                                           float dt);

/// Clears the script background and every staged actor.
void mano_play_stage_retire_script_stage(mano_play_stage_state_t *state);

/// Releases every owned string and list of the stage state.
void mano_play_stage_state_release(mano_play_stage_state_t *state);

#endif // MANO_GAME_UI_PLAY_STAGE_H
