#ifndef MANO_GAME_UI_INPUT_BLOCK_H
#define MANO_GAME_UI_INPUT_BLOCK_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

/// Holds the frame's interactive gate at one value for a scope and restores
/// the previous value when destroyed. A closed gate keeps every control drawn
/// inside the scope from reacting, as under a modal or a full-screen panel;
/// an explicitly opened one lets an overlay drawn over blocked content stay
/// live. Create before drawing the content and destroy once that content is
/// done.
typedef struct mano_input_block mano_input_block_t;

/// Closes the frame's interactive gate and remembers its previous value.
/// @return The guard, or NULL on allocation failure.
mano_input_block_t *mano_input_block_create(const mano_frame_t *frame);

/// Sets the frame's interactive gate to `interactive` and remembers its
/// previous value.
/// @return The guard, or NULL on allocation failure.
mano_input_block_t *mano_input_block_create_interactive(mano_frame_t *frame,
                                                        bool interactive);

/// Restores the previous interactive gate; NULL is a no-op.
void mano_input_block_destroy(mano_input_block_t *guard);

#endif // MANO_GAME_UI_INPUT_BLOCK_H
