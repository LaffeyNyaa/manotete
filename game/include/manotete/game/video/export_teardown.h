#ifndef MANOTETE_GAME_VIDEO_EXPORT_TEARDOWN_H
#define MANOTETE_GAME_VIDEO_EXPORT_TEARDOWN_H

#include <string>

#include "manotete/game/core/state.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"

namespace manotete::game::video::export_detail {
/** A unique hidden staging path for the interleaved PCM, so two running
    exports never overwrite each other's soundtrack. */
std::string make_pcm_path();

/** Ends the offscreen GPU capture if one is still bound. */
void release_capture(export_job_state &state);

/** Closes the offscreen preview in the script state, if it is still open. */
void end_preview(export_job_state &state, core::state &game);

/** Success teardown: releases the capture and preview, joins the audio worker
    and removes the staging file. */
void release_job(export_job_state &state, core::state &game);

/** Failure teardown: cancels the workers, removes the partial output and the
    staging file, and records why the job failed. */
void fail_job(export_job_state &state, core::state &game, export_error cause,
              std::string detail = {});

/** Cancels the job and removes whatever it wrote; false while the audio worker
    still has to leave its mix block, so the caller polls again next update. */
bool cancel_job(export_job_state &state, core::state &game);

/** Destructor teardown; the script state is already going away, so it only
    stops the workers and removes the staging file. */
void abandon_job(export_job_state &state);
} // namespace manotete::game::video::export_detail

#endif // MANOTETE_GAME_VIDEO_EXPORT_TEARDOWN_H
