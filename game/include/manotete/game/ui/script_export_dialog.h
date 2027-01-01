#ifndef MANO_GAME_UI_SCRIPT_EXPORT_DIALOG_H
#define MANO_GAME_UI_SCRIPT_EXPORT_DIALOG_H

#include <stdbool.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/panel_block.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;
typedef struct mano_video_export_session mano_video_export_session_t;

/// The path a first export offers, under the user's video folder when the
/// platform reports one. The caller frees the returned text.
mano_text_result_t
mano_script_export_dialog_default_path(const mano_game_t *game);

/// Opens the export settings dialog with the editor's defaults.
void mano_script_export_dialog_open(const mano_game_t *game,
                                    const mano_script_state_t *state);

/// Fades the settings dialog out without touching a running job.
void mano_script_export_dialog_dismiss_settings(
    const mano_script_state_t *state);

/// Cancels a pending overwrite prompt.
void mano_script_export_dismiss_overwrite(const mano_game_t *game);

/// Advances both fades every frame, even while the settings dialog is only
/// fading out, so the overwrite prompt cannot outlive it.
void mano_script_export_dialog_advance(mano_video_export_session_t *session,
                                       const mano_frame_t *frame);

/// Draws the resolution, frame rate and path rows of the settings dialog.
void mano_script_export_dialog_draw_setting_rows(
    const mano_frame_t *frame, const mano_game_t *game,
    const mano_video_export_session_t *session, const mano_panel_block_t *block,
    mano_rect_t content, float opacity);

/// Draws the footer of the settings dialog; confirming asks first when the
/// target file would be replaced.
void mano_script_export_dialog_draw_settings_footer(
    const mano_game_t *game, mano_video_export_session_t *session,
    const mano_frame_t *frame, mano_rect_t content, float opacity);

/// Confirms replacing the file the export would overwrite.
void mano_script_export_dialog_draw_overwrite_prompt(
    const mano_game_t *game, mano_video_export_session_t *session,
    const mano_frame_t *frame);

/// Draws the settings dialog and its overwrite prompt.
void mano_script_export_dialog_draw_settings(const mano_game_t *game,
                                             const mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_EXPORT_DIALOG_H
