#ifndef MANO_ENGINE_UI_MODAL_SCOPE_H
#define MANO_ENGINE_UI_MODAL_SCOPE_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

/// Opens a modal for the rest of its scope: dims the frame behind it and, while
/// `block_input` holds, keeps the content drawn underneath from reacting, which
/// returns when the scope ends. The handle is opaque; create it on entry to the
/// modal's scope and destroy it on exit.
typedef struct mano_modal_scope mano_modal_scope_t;

/// Opens the scope: paints the modal backdrop over `target` and, when
/// `block_input` holds, closes the frame's pointer gate until the scope is
/// destroyed.
/// @param target Frame the modal covers.
/// @param opacity Opacity of the backdrop, clamped to [0, 1].
/// @param block_input True to keep the content underneath from reacting.
/// @return The scope, or NULL when it cannot be allocated.
mano_modal_scope_t *mano_modal_scope_create(mano_frame_t *target, float opacity,
                                            bool block_input);

/// Closes the scope, restoring the pointer gate when it was blocked; NULL is a
/// no-op.
void mano_modal_scope_destroy(mano_modal_scope_t *scope);

#endif // MANO_ENGINE_UI_MODAL_SCOPE_H
