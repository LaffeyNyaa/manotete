#include "manotete/game/ui/script_export_progress_dialog.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/scalar.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/ui_text.h"
#include "manotete/game/video/export_job.h"

static float
mano_script_export_overall_progress(const mano_video_export_job_t *job) {
    switch (mano_video_export_job_phase(job)) {
    case MANO_VIDEO_EXPORT_PHASE_PREPARING:
        return MANO_SCRIPT_EXPORT_PREPARING_SHARE *
               mano_scalar_clamp_unit(
                   mano_video_export_job_audio_progress(job));
    case MANO_VIDEO_EXPORT_PHASE_RENDERING:
        return MANO_SCRIPT_EXPORT_PREPARING_SHARE +
               (MANO_SCRIPT_EXPORT_RENDERING_SHARE *
                mano_scalar_clamp_unit(mano_video_export_job_progress(job) /
                                       MANO_SCRIPT_EXPORT_RENDERING_COMPLETE));
    case MANO_VIDEO_EXPORT_PHASE_FINISHING:
        return MANO_SCRIPT_EXPORT_PREPARING_SHARE +
               MANO_SCRIPT_EXPORT_RENDERING_SHARE +
               (MANO_SCRIPT_EXPORT_FINISHING_SHARE *
                mano_scalar_clamp_unit(
                    (mano_video_export_job_progress(job) -
                     MANO_SCRIPT_EXPORT_RENDERING_COMPLETE) /
                    (1.0F - MANO_SCRIPT_EXPORT_RENDERING_COMPLETE)));
    case MANO_VIDEO_EXPORT_PHASE_DONE:
        return 1.0F;
    default:
        return 0.0F;
    }
}

void mano_script_export_progress_dialog_draw_bar(
    const mano_frame_t *frame, mano_rect_t box,
    mano_script_export_bar_fade_t fade) {
    const float amount = mano_scalar_clamp_unit(fade.fraction);

    const mano_text_result_t percent =
        mano_script_format("videoExportPercent", (int)lroundf(amount * 100.0F));

    const char *percent_text = percent.status == MANO_OK ? percent.text : "";

    mano_progress_bar_style_t style = mano_progress_bar_style_default();
    style.radius = mano_uniform_corners(box.h * 0.5F);
    style.track = mano_theme_input;
    style.border = mano_theme_border;
    style.fill = mano_theme_blue;
    style.text = mano_theme_body_text;
    style.label_inset = MANO_THEME_STROKE;
    style.fill_floor = style.radius.top_left;
    style.opacity = fade.opacity;
    style.percent_text = percent_text;
    style.percent_text_size = strlen(percent_text);

    mano_surface_painter_t *surfaces = mano_frame_surfaces(frame);

    mano_progress_bar_paint(mano_surface_painter_draw(surfaces),
                            mano_surface_painter_text(surfaces), box, amount,
                            &style);

    free(percent.text);
}

mano_script_export_progress_state_t
mano_script_export_progress_dialog_sync(mano_video_export_session_t *session,
                                        const mano_frame_t *frame) {
    const mano_video_export_phase_t phase =
        mano_video_export_job_phase(session->job);

    const bool terminal = phase == MANO_VIDEO_EXPORT_PHASE_IDLE ||
                          phase == MANO_VIDEO_EXPORT_PHASE_DONE ||
                          phase == MANO_VIDEO_EXPORT_PHASE_FAILED ||
                          phase == MANO_VIDEO_EXPORT_PHASE_CANCELLED;

    mano_fade_sync(&session->progress, !terminal);

    mano_fade_advance(&session->progress,
                      mano_frame_metrics_dt(mano_frame_metrics_of(frame)));

    if (!terminal) {
        const float overall = mano_script_export_overall_progress(session->job);

        if (overall > session->shown) {
            session->shown = overall;
        }
    } else if (phase == MANO_VIDEO_EXPORT_PHASE_DONE) {
        session->shown = 1.0F;
    }

    const mano_script_export_progress_state_t result = {phase, terminal};
    return result;
}

void mano_script_export_progress_dialog_sync_title(
    const mano_video_export_session_t *session, mano_video_export_phase_t phase,
    bool terminal) {
    const char *title = mano_script_tr("videoExporting");

    switch (phase) {
    case MANO_VIDEO_EXPORT_PHASE_PREPARING:
        title = mano_script_tr("videoExportPreparing");
        break;
    case MANO_VIDEO_EXPORT_PHASE_FINISHING:
        title = mano_script_tr("videoExportFinishing");
        break;
    case MANO_VIDEO_EXPORT_PHASE_CANCELLED:
        title = mano_script_tr("videoExportCancelling");
        break;
    default:
        break;
    }

    if (session->cancelling) {
        title = mano_script_tr("videoExportCancelling");
    }

    if (!terminal || session->progress_title == NULL ||
        session->progress_title[0] == '\0') {
        (void)mano_ui_text_replace(&session->progress_title, title,
                                   strlen(title));
    }
}

void mano_script_export_progress_dialog_draw_cancel(
    const mano_frame_t *frame, mano_video_export_session_t *session,
    mano_rect_t footer, float opacity, bool terminal) {
    const float cancel_gap = 8.0F;
    const float cancel_width = (footer.w - cancel_gap) * 0.5F;

    const mano_rect_t cancel_box = {
        footer.x + cancel_width + cancel_gap,
        footer.y,
        cancel_width,
        footer.h,
    };

    const mano_script_chrome_look_t look = {
        false,
        false,
        !session->cancelling,
        MANO_THEME_BODY_SIZE,
    };

    // Cancel stays live even while a screen transition gates the rest of the
    // frame; only the interactive gate is scoped through the shared guard.
    mano_focus_state_t *focus = mano_frame_focus(frame);
    const bool was_blocked = mano_focus_state_blocked(focus);
    mano_focus_state_set_blocked(focus, false);

    mano_input_block_t *guard = mano_input_block_create_interactive(
        frame, !terminal && mano_fade_revealed(&session->progress));

    const char *cancel = mano_script_tr("commonCancel");

    if (mano_script_edit_chrome_button(
            frame, mano_widget_key("video-export-cancel", 19U), cancel_box,
            cancel, strlen(cancel), opacity, look)) {
        session->cancelling = true;
        mano_video_export_job_cancel(session->job);
    }

    mano_input_block_destroy(guard);
    mano_focus_state_set_blocked(focus, was_blocked);
}
