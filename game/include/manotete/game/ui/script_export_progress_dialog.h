#ifndef MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H
#define MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/video/export_job_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_video_export_session mano_video_export_session_t;

/// How far the export has filled the bar and how visible the bar is; one
/// struct so the two floats cannot trade places.
typedef struct mano_script_export_bar_fade {
    float fraction;
    float opacity;
} mano_script_export_bar_fade_t;

/// The phase the job reports and whether it is one the dialog lingers on
/// before it fades out.
typedef struct mano_script_export_progress_state {
    mano_video_export_phase_t phase;
    bool terminal;
} mano_script_export_progress_state_t;

/// Draws the bar at one fraction and opacity.
void mano_script_export_progress_dialog_draw_bar(
    mano_frame_t *frame, mano_rect_t box, mano_script_export_bar_fade_t fade);

/// Advances the dialog's fade and the bar's monotonic fraction.
mano_script_export_progress_state_t
mano_script_export_progress_dialog_sync(mano_video_export_session_t *session,
                                        mano_frame_t *frame);

/// Keeps one title for the whole fade out of a terminal state.
void mano_script_export_progress_dialog_sync_title(
    mano_video_export_session_t *session, mano_video_export_phase_t phase,
    bool terminal);

/// Draws the cancel button and gates input until the job ends.
void mano_script_export_progress_dialog_draw_cancel(
    mano_frame_t *frame, mano_video_export_session_t *session,
    mano_rect_t footer, float opacity, bool terminal);

/// Draws the progress dialog for a running export job.
void mano_script_export_draw_progress(mano_game_t *game,
                                      mano_script_state_t *state);

/// Advances the running export job and reports its result in the editor.
void mano_script_export_progress_dialog_update(mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_H
