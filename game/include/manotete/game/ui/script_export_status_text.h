#ifndef MANO_GAME_UI_SCRIPT_EXPORT_STATUS_TEXT_H
#define MANO_GAME_UI_SCRIPT_EXPORT_STATUS_TEXT_H

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/video/export_job_types.h"

/// Formats the status line for one chosen resolution and frame rate.
/// @return OK and the owned status text, which the caller frees.
mano_text_result_t
mano_script_export_status_text(const mano_video_export_settings_t *chosen);

#endif // MANO_GAME_UI_SCRIPT_EXPORT_STATUS_TEXT_H
