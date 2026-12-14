#ifndef MANOTETE_GAME_VIDEO_EXPORT_SNAPSHOT_H
#define MANOTETE_GAME_VIDEO_EXPORT_SNAPSHOT_H

#include "manotete/game/core/state.h"
#include "manotete/game/video/export_job_state.h"

namespace manotete::game::video::export_detail {
/** Copies everything the export replays out of the open script and its bound
    map, so later edits cannot change a running job; throws without a script. */
void snapshot_plan(export_job_state &state, core::state &game);
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_SNAPSHOT_H
