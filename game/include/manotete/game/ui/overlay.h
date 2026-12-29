#ifndef MANO_GAME_UI_OVERLAY_H
#define MANO_GAME_UI_OVERLAY_H

#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"

/// Draws the hud readout, busy and error dialogs, and the export progress
/// overlay over the current frame; `mano_overlay_blocking` reports whether a
/// blocking overlay owns input for this frame.
void mano_screen_host_draw_overlays(const mano_screen_host_t *host);

#endif // MANO_GAME_UI_OVERLAY_H
