#ifndef MANO_GAME_UI_INPUT_BLOCK_H
#define MANO_GAME_UI_INPUT_BLOCK_H

#include "manotete/engine/ui/frame.h"

/// Keeps every control drawn inside its scope from reacting, as under a modal
/// or a full-screen panel. Create before drawing the blocked content and
/// destroy once that content is done.
typedef struct mano_input_block mano_input_block_t;

/// Closes the frame's interactive gate and remembers its previous value.
/// @return The guard, or NULL on allocation failure.
mano_input_block_t *mano_input_block_create(mano_frame_t *frame);

/// Restores the previous interactive gate; NULL is a no-op.
void mano_input_block_destroy(mano_input_block_t *guard);

#endif // MANO_GAME_UI_INPUT_BLOCK_H
