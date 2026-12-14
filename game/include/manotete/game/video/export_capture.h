#ifndef MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_H
#define MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_H

#include "manotete/game/core/state.h"
#include "manotete/game/video/export_job_state.h"

namespace manotete::game::video::export_detail {
/** Renders one exported frame into `state.captured`, scaled to the output size
    when the capture runs larger; the GPU capture bracket always closes. */
bool render_frame(export_job_state &state, core::state &game);
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_CAPTURE_H
