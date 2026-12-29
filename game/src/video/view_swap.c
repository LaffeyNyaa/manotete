#include "manotete/game/video/view_swap.h"

#include <stddef.h>
#include <stdlib.h>

#include "manotete/game/core/game.h"

struct mano_video_view_swap {
    mano_game_t *game;
    mano_script_state_t *saved;
    mano_script_state_t **owner;
};

mano_video_view_swap_t *
mano_video_view_swap_create(mano_game_t *game, mano_script_state_t **owner) {
    if (game == NULL || owner == NULL) {
        return NULL;
    }

    mano_script_state_t **slot = mano_game_script_view_slot(game);

    if (slot == NULL) {
        return NULL;
    }

    mano_video_view_swap_t *swap = calloc(1U, sizeof(*swap));

    if (swap == NULL) {
        return NULL;
    }

    swap->game = game;
    swap->owner = owner;
    swap->saved = *slot;
    *slot = *owner;
    *owner = NULL;
    return swap;
}

void mano_video_view_swap_destroy(mano_video_view_swap_t *swap) {
    if (swap == NULL) {
        return;
    }

    mano_script_state_t **slot = mano_game_script_view_slot(swap->game);

    if (slot != NULL) {
        *swap->owner = *slot;
        *slot = swap->saved;
    }

    swap->saved = NULL;
    free(swap);
}
