#ifndef MANO_GAME_UI_PLAY_SNAPSHOT_PAINTER_H
#define MANO_GAME_UI_PLAY_SNAPSHOT_PAINTER_H

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_stage_snapshot mano_play_stage_snapshot_t;

/// Paints a frozen stage snapshot — its fill, background and sprites — the way
/// the live stage draws them.
void mano_play_snapshot_painter_draw(const mano_game_t *game,
                                     const mano_frame_t *frame,
                                     const mano_play_stage_snapshot_t *snapshot,
                                     float opacity);

#endif // MANO_GAME_UI_PLAY_SNAPSHOT_PAINTER_H
