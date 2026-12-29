#include "manotete/game/ui/play_items_backpack.h"
#include "manotete/game/ui/play_shared.h"

void mano_play_items_backpack_close(mano_play_items_backpack_state_t *state) {
    if (state == NULL) {
        return;
    }

    state->open = false;
    state->give_open = false;
    state->selected = 0;
    state->shown = 0;
    mano_play_fade_reset(&state->detail);
    state->strip_target = 0.0F;
    state->strip_offset = 0.0F;
    state->strip_velocity = 0.0F;
}

void mano_play_items_backpack_close_give(
    mano_play_items_backpack_state_t *state) {
    if (state != NULL) {
        state->give_open = false;
    }
}
