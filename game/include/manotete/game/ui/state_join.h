#ifndef MANO_GAME_UI_STATE_JOIN_H
#define MANO_GAME_UI_STATE_JOIN_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/state_join_types.h"

/// Assigns a NUL-terminated copy of `value` of `size` bytes to `text`, growing
/// its buffer with `realloc` as needed; a failed allocation leaves `text`
/// untouched.
void mano_text_buffer_assign(mano_text_buffer_t *text, const char *value,
                             size_t size);

typedef struct mano_role_grid_cache mano_role_grid_cache_t;

/// Releases the cache held by `state`; NULL is a no-op.
void mano_role_select_state_destroy(mano_role_select_state_t *state);

void mano_join_state_init(mano_join_state_t *state);

void mano_join_state_destroy(mano_join_state_t *state);

void mano_new_game_state_init(mano_new_game_state_t *state);

void mano_new_game_state_destroy(mano_new_game_state_t *state);

#endif // MANO_GAME_UI_STATE_JOIN_H
