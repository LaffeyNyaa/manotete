#ifndef MANO_GAME_UI_PLAY_NAVIGATION_H
#define MANO_GAME_UI_PLAY_NAVIGATION_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;

/// Whether a layer of the shell covers the play screen.
bool mano_play_navigation_overlay_visible(const mano_game_t *game);

/// Closes every play layer and raises the return confirmation.
void mano_play_navigation_open_return_confirmation(const mano_game_t *game,
                                                   const mano_frame_t *frame);

/// Paints the confirmation while it fades in or out.
void mano_play_navigation_draw_return_confirmation(const mano_game_t *game,
                                                   const mano_frame_t *frame,
                                                   bool interactive);

/// Drops both widget focus and text focus.
void mano_play_navigation_clear_text_focus(const mano_frame_t *frame);

/// Handles Escape and Enter for the play screen.
void mano_play_navigation_handle_keys(const mano_game_t *game,
                                      const mano_frame_t *frame, bool blocked);

#endif // MANO_GAME_UI_PLAY_NAVIGATION_H
