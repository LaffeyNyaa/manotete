#include "manotete/game/ui/input_block.h"

#include <stdlib.h>

#include "manotete/engine/ui/focus_state.h"

struct mano_input_block {
    mano_frame_t *frame;
    bool saved;
};

mano_input_block_t *mano_input_block_create(mano_frame_t *frame) {
    if (frame == NULL) {
        return NULL;
    }

    mano_input_block_t *guard = malloc(sizeof(*guard));

    if (guard == NULL) {
        return NULL;
    }

    guard->frame = frame;
    guard->saved = mano_focus_state_interactive(mano_frame_focus(frame));
    mano_focus_state_set_interactive(mano_frame_focus(frame), false);
    return guard;
}

void mano_input_block_destroy(mano_input_block_t *guard) {
    if (guard == NULL) {
        return;
    }

    mano_focus_state_set_interactive(mano_frame_focus(guard->frame),
                                     guard->saved);

    free(guard);
}
