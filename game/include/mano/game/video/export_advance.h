#pragma once

#include "mano/game/core/state.h"
#include "mano/game/video/export.h"
#include "mano/game/video/export_job_state.h"

namespace mano::game::video::export_detail {

/** Drives one update: cancellation is polled here instead of joining on the
    frame that asked for it, so no phase can block the editor. */
export_phase advance(export_job_state &state, core::state &game);

} // namespace mano::game::video::export_detail
