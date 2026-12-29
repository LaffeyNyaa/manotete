#ifndef MANO_GAME_UI_PANEL_BLOCK_H
#define MANO_GAME_UI_PANEL_BLOCK_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"

typedef struct mano_frame mano_frame_t;

/// Keeps the controls a dropdown panel covers from taking its clicks while the
/// rest of the screen still reacts, so an outside press can close it.
typedef struct mano_panel_block mano_panel_block_t;

/// Opens a panel input scope on `frame`.
/// @return The scope, or NULL on allocation failure; release with
/// `mano_panel_block_destroy`.
mano_panel_block_t *mano_panel_block_create(mano_frame_t *frame);

/// Closes `scope` and restores the frame's input gate; NULL is a no-op.
void mano_panel_block_destroy(mano_panel_block_t *scope);

/// Blocks input while the panel of an open dropdown covers the mouse.
void mano_panel_block_cover(mano_panel_block_t *scope, bool open,
                            mano_rect_t value_box, size_t option_count);

#endif // MANO_GAME_UI_PANEL_BLOCK_H
