#ifndef MANO_GAME_UI_PLAY_TIMELINE_METER_H
#define MANO_GAME_UI_PLAY_TIMELINE_METER_H

#include <stdbool.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

/// Advances the seek press glide and returns the meter colour for this frame.
mano_color_t mano_play_timeline_meter_color(const mano_frame_t *frame,
                                            bool dragging);

/// Fills the played fraction of the track, rounded at both ends.
void mano_play_timeline_meter_fill(const mano_frame_t *frame, mano_rect_t bar,
                                   float fraction, mano_color_t meter);

#endif // MANO_GAME_UI_PLAY_TIMELINE_METER_H
