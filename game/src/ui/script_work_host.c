#include "manotete/game/ui/script_work_host.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_dialog.h"
#include "manotete/game/ui/script_export_progress_dialog.h"
#include "manotete/game/ui/script_voice_batch.h"
#include "manotete/game/ui/script_voice_job.h"
#include "manotete/game/ui/script_voice_panel_view.h"

struct mano_script_work_host {
    mano_game_t *owner;
    mano_script_voice_job_manager_t *voice_jobs;
};

mano_script_work_host_t *mano_script_work_host_create(mano_game_t *owner) {
    mano_script_work_host_t *host = calloc(1U, sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->owner = owner;
    return host;
}

void mano_script_work_host_destroy(mano_script_work_host_t *host) {
    if (host == NULL) {
        return;
    }

    if (host->voice_jobs != NULL) {
        mano_script_voice_job_manager_destroy(host->voice_jobs);
        free(host->voice_jobs);
    }

    free(host);
}

mano_script_voice_job_manager_t *
mano_script_work_host_find_voice_jobs(const mano_script_work_host_t *host) {
    return host == NULL ? NULL : host->voice_jobs;
}

mano_script_voice_job_manager_t *
mano_script_work_host_voice_jobs(mano_script_work_host_t *host) {
    if (host == NULL) {
        return NULL;
    }

    if (host->voice_jobs == NULL) {
        host->voice_jobs = malloc(sizeof(*host->voice_jobs));

        if (host->voice_jobs == NULL) {
            return NULL;
        }

        mano_script_voice_job_manager_init(host->voice_jobs);
    }

    return host->voice_jobs;
}

mano_game_t *mano_script_work_host_owner(const mano_script_work_host_t *host) {
    return host->owner;
}

void mano_script_work_host_cancel(const mano_script_work_host_t *host) {
    mano_script_voice_batch_cancel(host->owner);
}

void mano_script_work_host_close_settings(const mano_script_work_host_t *host) {
    mano_script_state_t *state = mano_game_script_view(host->owner);

    if (state == NULL) {
        return;
    }

    if (mano_script_state_overwrite_pending(state)) {
        mano_script_export_dismiss_overwrite(host->owner);
        return;
    }

    mano_script_export_dialog_dismiss_settings(state);
}

void mano_script_work_host_draw_progress(const mano_script_work_host_t *host) {
    mano_script_state_t *state = mano_game_script_view(host->owner);

    if (state != NULL) {
        mano_script_export_draw_progress(host->owner, state);
    }
}

void mano_script_work_host_draw_right_column(
    const mano_script_work_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, float alpha) {
    mano_surface_painter_t *surfaces = mano_frame_surfaces(frame);
    const mano_rect_t panel = mano_script_edit_editor_right_column(frame);
    const mano_color_t face = mano_color_with_alpha(mano_theme_panel, 0xF0);

    const mano_panel_look_t look = {face, mano_theme_border,
                                    MANO_THEME_PANEL_RADIUS};

    mano_surface_painter_panel_surface(surfaces, panel, look, alpha);

    const mano_rect_t view = mano_rect_inset_uniform(panel, MANO_THEME_STROKE);

    const mano_script_voice_panel_view_bands_t bands =
        mano_script_voice_panel_view_bands(host->owner);

    const float height = mano_script_voice_panel_view_content_height(bands);

    const float inner_width = mano_scroll_content_width(view, height) -
                              (MANO_SCRIPT_EDIT_PANEL_PADDING_X * 2.0F);

    const mano_rect_t content = {
        view.x + MANO_SCRIPT_EDIT_PANEL_PADDING_X,
        view.y + MANO_SCRIPT_EDIT_PANEL_PADDING_Y,
        inner_width > 0.0F ? inner_width : 0.0F,
        0.0F,
    };

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame),
        mano_widget_key(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME,
                        sizeof(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME) - 1U),
        view, height);

    mano_script_line_t *line =
        mano_script_editor_host_selected_line(mano_game_script_ui(host->owner));

    float y = content.y - offset;

    const mano_rect_t title_box = {
        content.x,
        y + MANO_SCRIPT_EDIT_SECTION_MARGIN_TOP -
            MANO_SCRIPT_EDIT_SECTION_GLYPH_OFFSET,
        content.w,
        MANO_SCRIPT_EDIT_SECTION_HEIGHT,
    };

    const char *title =
        mano_locale_tr(mano_locale_instance(), "scriptVoiceTitle", 16);

    mano_script_edit_chrome_section_title(frame, title_box, title,
                                          strlen(title), alpha);

    y += bands.header;

    mano_script_voice_panel_view_draw_online_rows(frame, host->owner, alpha,
                                                  state, content, y);

    y += bands.online;

    const char *language =
        mano_script_voice_panel_view_speaker_language(host->owner, line);

    const mano_text_style_t language_style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_secondary, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_SCRIPT_VOICE_LANGUAGE_LINE_HEIGHT,
        MANO_FONT_FACE_BODY);

    const mano_rect_t language_box = {
        content.x,
        y,
        content.w,
        MANO_SCRIPT_VOICE_LANGUAGE_LINE_HEIGHT,
    };

    mano_surface_painter_draw_text(surfaces, language_box, language,
                                   language != NULL ? strlen(language) : 0,
                                   &language_style);

    y += bands.language;

    if (bands.tone > 0.0F) {
        mano_script_voice_panel_view_draw_tone_row(
            host->owner, frame, view, state, line, content, y, alpha);

        y += bands.tone;
    } else {
        mano_script_state_set_tone_open(state, false);
    }

    mano_script_voice_panel_view_draw_voice_buttons(host->owner, frame, state,
                                                    line, content, y, alpha);

    const mano_scroll_view_t scroll_view = {height, offset};

    const mano_widget_id_t scroll_id =
        mano_widget_key(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME,
                        sizeof(MANO_SCRIPT_EDIT_RIGHT_SCROLL_NAME) - 1U);

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, view,
                                scroll_view, alpha);
}

void mano_script_work_host_draw_settings(const mano_script_work_host_t *host) {
    mano_script_state_t *state = mano_game_script_view(host->owner);

    if (state != NULL) {
        mano_script_export_dialog_draw_settings(host->owner, state);
    }
}

void mano_script_work_host_generate(const mano_script_work_host_t *host,
                                    mano_script_voice_line_target_t target) {
    mano_script_voice_batch_generate(host->owner, target);
}

void mano_script_work_host_generate_all(const mano_script_work_host_t *host) {
    mano_script_voice_batch_generate_all(host->owner);
}

void mano_script_work_host_open_settings(const mano_script_work_host_t *host) {
    mano_script_state_t *state = mano_game_script_view(host->owner);

    if (state != NULL) {
        mano_script_export_dialog_open(host->owner, state);
    }
}

void mano_script_work_host_remove(const mano_script_work_host_t *host,
                                  mano_script_voice_line_target_t target) {
    mano_script_voice_batch_remove(host->owner, target);
}

void mano_script_work_host_export_update(const mano_script_work_host_t *host) {
    mano_script_export_progress_dialog_update(host->owner);
}

void mano_script_work_host_voice_update(const mano_script_work_host_t *host) {
    mano_script_voice_batch_update(host->owner);
}
