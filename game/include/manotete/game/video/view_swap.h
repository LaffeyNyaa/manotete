#ifndef MANO_GAME_VIDEO_VIEW_SWAP_H
#define MANO_GAME_VIDEO_VIEW_SWAP_H

#include "manotete/game/video/export_job_state.h"

/// Points the game's script view at one script state for the duration of a
/// block, restoring the editor's state on every exit path. `owner` must outlive
/// the swap.
typedef struct mano_video_view_swap mano_video_view_swap_t;

/// Swaps `game`'s script view to `*owner`; NULL on failure.
mano_video_view_swap_t *
mano_video_view_swap_create(mano_game_t *game, mano_script_state_t **owner);

/// Restores the saved script view and releases `swap`; NULL is a no-op.
void mano_video_view_swap_destroy(mano_video_view_swap_t *swap);

#endif // MANO_GAME_VIDEO_VIEW_SWAP_H
