#include "manotete/game/ui/play_menus.h"

#include <stdlib.h>

#include "manotete/game/ui/play_shared.h"

void mano_play_menus_close(mano_play_menus_state_t *state) {
    if (state == NULL) {
        return;
    }

    state->move_open = false;
    state->stand_open = false;
    state->expression_open = false;
    state->tone_open = false;
    state->preset_open = false;
    state->teleport_open = false;
    state->kind = MANO_PLAY_MENU_OPTION_NONE;
}

void mano_play_menus_release(mano_play_menus_state_t *state) {
    if (state == NULL) {
        return;
    }

    for (size_t index = 0; index < state->rows.count; ++index) {
        free(state->rows.items[index].label);
    }

    free(state->rows.items);
    state->rows.items = NULL;
    state->rows.count = 0;
    state->rows.capacity = 0;
    mano_play_menus_close(state);
}
