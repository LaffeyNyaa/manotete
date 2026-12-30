#ifndef MANO_GAME_UI_STATE_SCRIPT_H
#define MANO_GAME_UI_STATE_SCRIPT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/state_script_types.h"

#define MANO_SCRIPT_ACTOR_EXPRESSION_CACHE_LIMIT 8U

/// @return True while the mask covers the editor and blocks input.
bool mano_preview_black_blocking(const mano_preview_black_t *black);

/// Resets `state` to the initial editor state.
void mano_script_state_reset(mano_script_state_t *state);

/// Releases the owned fields of `state` without freeing `state` itself.
void mano_script_state_destroy(mano_script_state_t *state);

/// Reads the current scene and line indices of the editor view.
bool mano_script_state_selection(const mano_script_state_t *state,
                                 size_t *scene_index, size_t *line_index);

/// @return The scene index of the edited dialogue line, or 0 when unset.
size_t mano_script_state_text_scene_value(const mano_script_state_t *state);

/// @return The line index of the edited dialogue line, or 0 when unset.
size_t mano_script_state_text_line_value(const mano_script_state_t *state);

#endif // MANO_GAME_UI_STATE_SCRIPT_H
