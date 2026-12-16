#ifndef MANOTETE_GAME_VIDEO_EXPORT_ADVANCE_H
#define MANOTETE_GAME_VIDEO_EXPORT_ADVANCE_H

#include "manotete/game/core/state.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

namespace manotete::game::video::export_detail {
/** Drives one update: cancellation is polled here instead of joining on the
    frame that asked for it, so no phase can block the editor. */
export_phase advance(export_job_state &state, core::state &game);
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_ADVANCE_H
