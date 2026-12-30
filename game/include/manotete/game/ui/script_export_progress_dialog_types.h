#ifndef MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_TYPES_H
#define MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_TYPES_H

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

#endif // MANO_GAME_UI_SCRIPT_EXPORT_PROGRESS_DIALOG_TYPES_H
