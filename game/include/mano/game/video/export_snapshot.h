#pragma once

#include "mano/game/core/state.h"
#include "mano/game/video/export_job_state.h"

namespace mano::game::video::export_detail {

/** Copies everything the export replays out of the open script and its bound
    map, so later edits cannot change a running job; throws without a script. */
void snapshot_plan(export_job_state &state, core::state &game);

} // namespace mano::game::video::export_detail
