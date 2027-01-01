#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_progress_dialog.h"
#include "manotete/game/ui/script_export_status_text.h"
#include "manotete/game/video/export_job.h"

#define MANO_SCRIPT_EXPORT_PROGRESS_HEIGHT                                     \
    (MANO_FORM_DIALOG_CONTENT_TOP + MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT +      \
     MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT + MANO_SCRIPT_EXPORT_FOOTER_GAP +     \
     MANO_THEME_MODAL_FOOTER_HEIGHT + MANO_FORM_DIALOG_PADDING +               \
     MANO_THEME_STROKE)

void mano_script_export_draw_progress(const mano_game_t *game,
                                      const mano_script_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_video_export_session_t *session =
        mano_script_state_video_export(state);

    if (session->job == NULL) {
        return;
    }

    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    const mano_script_export_progress_state_t current =
        mano_script_export_progress_dialog_sync(session, frame);

    if (!mano_fade_visible(&session->progress)) {
        return;
    }

    const float opacity = mano_fade_alpha(&session->progress);

    mano_script_export_progress_dialog_sync_title(session, current.phase,
                                                  current.terminal);

    const char *title = session->progress_title != NULL
                            ? session->progress_title
                            : mano_script_tr("videoExportProgress");

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){MANO_SCRIPT_EXPORT_PROGRESS_WIDTH,
                              MANO_SCRIPT_EXPORT_PROGRESS_HEIGHT, 0.0F},
        title, strlen(title), opacity, true);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);

    const mano_video_export_settings_t *chosen =
        mano_video_export_job_chosen(session->job);

    const mano_text_result_t status =
        chosen != NULL ? mano_script_export_status_text(chosen)
                       : (mano_text_result_t){MANO_ERR_INVALID, NULL};

    const char *detail =
        status.status == MANO_OK && status.text != NULL ? status.text : "";

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    const mano_rect_t detail_box = {
        content.x,
        content.y + MANO_FORM_ROW_GAP,
        content.w,
        MANO_ROW_HEIGHT,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), detail_box,
                                   detail, strlen(detail), &style);

    free(status.text);

    const mano_rect_t progress_box = {
        content.x,
        mano_rect_bottom(detail_box) + MANO_FORM_ROW_GAP,
        content.w,
        MANO_ROW_HEIGHT,
    };

    const mano_script_export_bar_fade_t fade = {session->shown, opacity};
    mano_script_export_progress_dialog_draw_bar(frame, progress_box, fade);

    const mano_rect_t footer = {
        content.x,
        content.y + content.h - MANO_THEME_MODAL_FOOTER_HEIGHT,
        content.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    mano_script_export_progress_dialog_draw_cancel(frame, session, footer,
                                                   opacity, current.terminal);

    mano_dialog_window_destroy(shell);
}
