#ifndef MANO_GAME_UI_THUMBNAIL_REVEAL_H
#define MANO_GAME_UI_THUMBNAIL_REVEAL_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/fade.h"

/// Drives a thumbnail grid's shared reveal -- the settle gate plus the fade
/// every VRAM-revealed grid repeats. `hold_black` snaps the fade shut while
/// images are still loading instead of letting a grid pop in mid-fade.
/// @return The opacity the grid paints with this frame.
float mano_advance_thumbnail_reveal(const mano_frame_t *frame,
                                    const mano_fade_t *value, bool ready,
                                    bool hold_black);

#endif // MANO_GAME_UI_THUMBNAIL_REVEAL_H
