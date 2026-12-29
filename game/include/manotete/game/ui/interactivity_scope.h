#ifndef MANO_GAME_UI_INTERACTIVITY_SCOPE_H
#define MANO_GAME_UI_INTERACTIVITY_SCOPE_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

/// Turns the frame's interactivity off or on for one scope and restores it on
/// exit, so every screen that opens a modal closes the layers beneath it
/// through the same guard.
typedef struct mano_interactivity_scope {
    mano_frame_t *frame;
    bool restore;
} mano_interactivity_scope_t;

/// Sets `frame`'s interactivity to `value` and saves the previous state.
mano_interactivity_scope_t mano_interactivity_scope_begin(mano_frame_t *frame,
                                                          bool value);

/// Restores the interactivity state saved by `scope`.
void mano_interactivity_scope_end(mano_interactivity_scope_t *scope);

#endif // MANO_GAME_UI_INTERACTIVITY_SCOPE_H
