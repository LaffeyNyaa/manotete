#include "manotete/game/ui/export_result.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_script.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_types.h"

static const char *export_reason_key(mano_video_export_error_t error) {
    switch (error) {
    case MANO_VIDEO_EXPORT_ERROR_EMPTY:
        return "videoExportEmpty";
    case MANO_VIDEO_EXPORT_ERROR_ENCODER_UNAVAILABLE:
        return "videoExportEncoderUnavailable";
    case MANO_VIDEO_EXPORT_ERROR_ENCODE_FAILED:
        return "videoExportWriteFailed";
    default:
        return "videoExportFailed";
    }
}

void mano_export_result_report(const mano_game_t *game) {
    mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL) {
        return;
    }

    mano_video_export_job_t *job =
        (mano_video_export_job_t *)state->video_export.job;

    if (job == NULL) {
        return;
    }

    const mano_locale_t *locale = mano_locale_instance();

    const char *const chosen_path =
        mano_video_export_job_chosen(job) == NULL
            ? ""
            : (mano_video_export_job_chosen(job)->path == NULL
                   ? ""
                   : mano_video_export_job_chosen(job)->path);

    if (mano_video_export_job_phase(job) == MANO_VIDEO_EXPORT_PHASE_DONE) {
        mano_log_message_args(MANO_LOG_LEVEL_INFO, "logVideoExportFinished",
                              chosen_path);

        const mano_text_result_t message =
            mano_locale_format(locale, "videoExportDone", chosen_path);

        if (message.status == MANO_OK) {
            mano_screen_store_text(state->progress_title,
                                   sizeof(state->progress_title), message.text,
                                   strlen(message.text));

            free(message.text);
        }

        mano_fade_sync(&state->message_modal, true);
        return;
    }

    if (mano_video_export_job_phase(job) != MANO_VIDEO_EXPORT_PHASE_FAILED) {
        return;
    }

    const char *const error_path = mano_video_export_job_error_path(job);

    const char *path =
        error_path != NULL && error_path[0] != '\0' ? error_path : chosen_path;

    const mano_video_export_error_t error = mano_video_export_job_error(job);
    const char *reason = export_reason_key(error);

    mano_log_message_args(MANO_LOG_LEVEL_ERROR,
                          error == MANO_VIDEO_EXPORT_ERROR_AUDIO_FAILED
                              ? "logVideoExportAudioFailed"
                              : "logVideoExportFailed",
                          path);

    const char *detail = mano_video_export_job_error_detail(job);

    if (detail != NULL && detail[0] != '\0') {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logUnexpectedError",
                              detail);
    }

    const char *title = mano_locale_tr(locale, "videoExportFailed",
                                       sizeof("videoExportFailed") - 1U);

    const char *body = mano_locale_tr(locale, reason, strlen(reason));

    mano_game_show_error(game, title, title == NULL ? 0U : strlen(title), body,
                         body == NULL ? 0U : strlen(body));
}

void mano_screen_host_report_result(const mano_screen_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_export_result_report(mano_screen_host_owner(host));
}
