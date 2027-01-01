#include "manotete/game/ui/script_export_dialog.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_option_labels.h"
#include "manotete/game/ui/ui_text.h"
#include "manotete/game/video/export_job.h"

#define MANO_SCRIPT_EXPORT_PATH_GAP 8.0F
#define MANO_SCRIPT_EXPORT_PATH_TEXT_INSET 10.0F

static bool mano_script_export_target_exists(const char *path) {
    if (path == NULL || path[0] == '\0' ||
        mano_file_io_is_content_uri(path, strlen(path))) {
        return false;
    }

    bool exists = false;

    const mano_status_t status =
        mano_file_io_exists(path, strlen(path), &exists);

    return status == MANO_OK && exists;
}

static void mano_script_export_start(const mano_game_t *game,
                                     mano_video_export_session_t *session) {
    const int resolution =
        session->resolution < 0
            ? 0
            : (session->resolution >= MANO_SCRIPT_EXPORT_RESOLUTION_COUNT
                   ? MANO_SCRIPT_EXPORT_RESOLUTION_COUNT - 1
                   : session->resolution);

    const int frame_rate =
        session->frame_rate < 0
            ? 0
            : (session->frame_rate >= MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT
                   ? MANO_SCRIPT_EXPORT_FRAME_RATE_COUNT - 1
                   : session->frame_rate);

    mano_video_export_settings_t chosen;
    memset(&chosen, 0, sizeof(chosen));
    chosen.path = session->path;
    chosen.width = mano_script_export_resolutions[resolution][0];
    chosen.height = mano_script_export_resolutions[resolution][1];
    chosen.frame_rate = mano_script_export_frame_rates[frame_rate];

    mano_script_export_dialog_dismiss_settings(mano_game_script_view(game));
    mano_fade_reset(&session->progress);
    mano_fade_sync(&session->progress, true);
    session->shown = 0.0F;
    session->cancelling = false;
    (void)mano_ui_text_replace(&session->progress_title, "", 0);

    session->job = mano_video_export_job_create();

    if (session->job == NULL) {
        mano_fade_sync(&session->progress, false);
    } else {
        mano_video_export_job_start(session->job, game, &chosen);
    }
}

static void mano_script_export_choice_pick(int index, void *user) {
    int *selected = user;
    *selected = index;
}

static void mano_script_export_draw_choice_row(
    const mano_frame_t *frame, const mano_panel_block_t *block,
    mano_rect_t control, const char *const *options, size_t count,
    mano_widget_id_t id, mano_dropdown_state_t *state, int *selected,
    float opacity) {
    if (count == 0) {
        return;
    }

    mano_dropdown_state_sync(state, state->open, *selected, count);

    const mano_dropdown_field_spec_t spec = {
        .id = id,
        .value_box = control,
        .options = options,
        .count = count,
        .state = state,
        .on_pick = mano_script_export_choice_pick,
        .pick_user = selected,
        .covered = block,
        .look = {.enabled = true, .opacity = opacity},
    };

    mano_dropdown_field_draw(frame, &spec);

    *selected = mano_dropdown_state_index(state);
}

static void mano_script_export_draw_path_row(
    const mano_frame_t *frame, const mano_game_t *game, mano_rect_t control,
    const mano_video_export_session_t *session, float opacity) {
    const char *browse = mano_script_tr("videoExportBrowse");

    const float measured_browse = mano_screen_button_width(
        frame, browse, strlen(browse),
        (mano_button_metrics_t){16, 12.0F, MANO_ROW_HEIGHT});

    const float browse_width =
        measured_browse > 96.0F ? measured_browse : 96.0F;

    const mano_rect_t browse_box = {
        control.x + control.w - browse_width,
        control.y,
        browse_width,
        control.h,
    };

    const mano_rect_t path_box = {
        control.x,
        control.y,
        control.w - browse_width - MANO_SCRIPT_EXPORT_PATH_GAP,
        control.h,
    };

    const float radius = MANO_THEME_INPUT_RADIUS;

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, path_box, mano_color_scaled_alpha(mano_theme_input, opacity),
        mano_uniform_corners(radius));

    mano_draw_list_fill_rounded(
        draw,
        (mano_rect_t){path_box.x, path_box.y, path_box.w, MANO_THEME_STROKE},
        mano_color_scaled_alpha(mano_theme_border, opacity),
        mano_uniform_corners(radius));

    const char *path = session->path != NULL ? session->path : "";

    const mano_text_style_t style = mano_make_text_style(
        MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_LEFT, control.h, MANO_FONT_FACE_BODY);

    const float text_width =
        path_box.w > (MANO_SCRIPT_EXPORT_PATH_TEXT_INSET * 2.0F)
            ? path_box.w - (MANO_SCRIPT_EXPORT_PATH_TEXT_INSET * 2.0F)
            : 0.0F;

    char *elided = NULL;

    if (mano_text_engine_elide(
            mano_surface_painter_text(mano_frame_surfaces(frame)), path,
            strlen(path), &style, text_width, MANO_TEXT_ELIDE_START,
            &elided) != MANO_OK) {
        elided = NULL;
    }

    const char *shown = elided != NULL ? elided : path;

    const mano_rect_t text_box = {
        path_box.x + MANO_SCRIPT_EXPORT_PATH_TEXT_INSET,
        path_box.y,
        text_width,
        path_box.h,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), text_box, shown,
                                   strlen(shown), &style);

    free(elided);

    const mano_script_chrome_look_t look = {false, false, true, 16};

    if (mano_script_edit_chrome_button(
            frame,
            mano_widget_key("video-export-browse",
                            sizeof("video-export-browse") - 1U),
            browse_box, browse, strlen(browse), opacity, look)) {
        mano_dialog_host_open_save_dialog(
            mano_game_dialogs(game), MANO_DIALOG_KIND_VIDEO_EXPORT,
            "videoExportFilter", sizeof("videoExportFilter") - 1U, "mp4",
            sizeof("mp4") - 1U, "", 0U);
    }
}

void mano_script_export_dialog_advance(mano_video_export_session_t *session,
                                       const mano_frame_t *frame) {
    const float delta = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    if (!session->settings_open) {
        mano_fade_sync(&session->settings, false);
    }

    mano_fade_sync(&session->overwrite, session->overwrite_pending);
    mano_fade_advance(&session->settings, delta);
    mano_fade_advance(&session->overwrite, delta);

    if (session->settings_open && mano_fade_released(&session->settings)) {
        session->settings_open = false;
    }
}

void mano_script_export_dialog_draw_setting_rows(
    const mano_frame_t *frame, const mano_game_t *game,
    const mano_video_export_session_t *session, const mano_panel_block_t *block,
    mano_rect_t content, float opacity) {
    const mano_row_share_t share = {0.34F};
    float top = content.y + MANO_FORM_ROW_GAP;

    mano_script_export_option_labels_t labels;

    if (mano_script_export_option_labels(&labels) != MANO_OK) {
        return;
    }

    const char **resolution_labels =
        malloc(labels.resolutions.count * sizeof(*resolution_labels));

    const char **rate_labels =
        malloc(labels.frame_rates.count * sizeof(*rate_labels));

    if (resolution_labels != NULL && rate_labels != NULL) {
        for (size_t i = 0; i < labels.resolutions.count; ++i) {
            resolution_labels[i] = labels.resolutions.items[i];
        }

        for (size_t i = 0; i < labels.frame_rates.count; ++i) {
            rate_labels[i] = labels.frame_rates.items[i];
        }

        const char *resolution_label = mano_script_tr("videoExportResolution");

        const mano_row_boxes_t resolution_row = mano_form_field_row_begin(
            frame, &(mano_form_field_row_t){
                       .area = content,
                       .top = top,
                       .share = share,
                       .label = resolution_label,
                       .label_size = strlen(resolution_label),
                       .opacity = opacity,
                   });

        mano_script_export_draw_choice_row(
            frame, block, resolution_row.control, resolution_labels,
            labels.resolutions.count,
            mano_widget_key("video-export-resolution",
                            sizeof("video-export-resolution") - 1U),
            &session->resolution_dropdown, &session->resolution, opacity);

        top += MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;

        const char *frame_rate_label = mano_script_tr("videoExportFrameRate");

        const mano_row_boxes_t frame_rate_row = mano_form_field_row_begin(
            frame, &(mano_form_field_row_t){
                       .area = content,
                       .top = top,
                       .share = share,
                       .label = frame_rate_label,
                       .label_size = strlen(frame_rate_label),
                       .opacity = opacity,
                   });

        mano_script_export_draw_choice_row(
            frame, block, frame_rate_row.control, rate_labels,
            labels.frame_rates.count,
            mano_widget_key("video-export-fps",
                            sizeof("video-export-fps") - 1U),
            &session->frame_rate_dropdown, &session->frame_rate, opacity);
    }

    free(resolution_labels);
    free(rate_labels);
    mano_text_list_destroy(&labels.resolutions);
    mano_text_list_destroy(&labels.frame_rates);

    top += MANO_ROW_HEIGHT + MANO_FORM_ROW_GAP;
    const char *path_label = mano_script_tr("videoExportPath");

    const mano_row_boxes_t path_row =
        mano_form_field_row_begin(frame, &(mano_form_field_row_t){
                                             .area = content,
                                             .top = top,
                                             .share = share,
                                             .label = path_label,
                                             .label_size = strlen(path_label),
                                             .opacity = opacity,
                                         });

    mano_script_export_draw_path_row(frame, game, path_row.control, session,
                                     opacity);
}

void mano_script_export_dialog_draw_settings_footer(
    const mano_game_t *game, mano_video_export_session_t *session,
    const mano_frame_t *frame, mano_rect_t content, float opacity) {
    const mano_rect_t footer = {
        content.x,
        content.y + content.h - MANO_THEME_MODAL_FOOTER_HEIGHT,
        content.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const char *confirm = mano_script_tr("videoExportStart");
    const char *cancel = mano_script_tr("commonCancel");

    const mano_dialog_labels_t labels = {
        confirm,
        strlen(confirm),
        cancel,
        strlen(cancel),
    };

    const mano_dialog_look_t look = {
        true,
        false,
        session->path != NULL && session->path[0] != '\0',
        opacity,
    };

    const mano_dialog_action_t action =
        mano_form_dialog_footer(frame, footer, labels, look,
                                mano_widget_key("export-dialog-confirm", 21U),
                                mano_widget_key("export-dialog-cancel", 20U));

    if (action == MANO_DIALOG_ACTION_CONFIRM) {
        if (mano_script_export_target_exists(session->path)) {
            session->resolution_dropdown.open = false;
            session->frame_rate_dropdown.open = false;
            session->overwrite_pending = true;
        } else {
            mano_script_export_start(game, session);
        }
    } else if (action == MANO_DIALOG_ACTION_CANCEL) {
        mano_script_export_dialog_dismiss_settings(mano_game_script_view(game));
    }
}

void mano_script_export_dialog_draw_overwrite_prompt(
    const mano_game_t *game, mano_video_export_session_t *session,
    const mano_frame_t *frame) {
    if (!session->overwrite_pending &&
        !mano_fade_visible(&session->overwrite)) {
        return;
    }

    const bool prompt_interactive = session->overwrite_pending &&
                                    mano_fade_revealed(&session->overwrite) &&
                                    mano_fade_revealed(&session->settings);

    const mano_text_result_t body = mano_script_format(
        "videoExportOverwriteBody", session->path != NULL ? session->path : "");

    const char *body_text =
        body.status == MANO_OK && body.text != NULL ? body.text : "";

    const char *title = mano_script_tr("videoExportOverwriteTitle");
    const char *confirm = mano_script_tr("dialogOverwriteTitle");

    const mano_card_dialog_action_t choice = mano_cards_draw_package_modal(
        frame, session->overwrite.current, prompt_interactive, title,
        strlen(title), body_text, strlen(body_text), confirm, strlen(confirm),
        true, false);

    free(body.text);

    if (choice == MANO_CARD_DIALOG_ACTION_CONFIRM) {
        session->overwrite_pending = false;
        mano_script_export_start(game, session);
    } else if (choice == MANO_CARD_DIALOG_ACTION_CANCEL) {
        session->overwrite_pending = false;
    }
}
