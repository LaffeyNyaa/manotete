#pragma once

#include "mano/game/core/state.h"
#include "mano/game/video/export_job_state.h"

namespace mano::game::video::export_detail {

/** Renders one exported frame into `state.captured`, scaled to the output size
    when the capture runs larger; the GPU capture bracket always closes. */
bool render_frame(export_job_state &state, core::state &game);

} // namespace mano::game::video::export_detail
