#include "manotete/game/ui/lobby_loading_panel.h"

#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/ui/lobby_panel.h"
#include "manotete/game/ui/screen.h"

#define MANO_LOADING_PADDING 24.0F
#define MANO_LOADING_TITLE_LINE 29.0F
#define MANO_LOADING_TRACK_GAP 18.0F
#define MANO_LOADING_TRACK_HEIGHT 24.0F
#define MANO_LOADING_DETAIL_GAP 12.0F
#define MANO_LOADING_LINE_HEIGHT 22.0F
#define MANO_LOADING_TITLE_SIZE 24

static const char *text_or_empty(const char *text) {
    return text != NULL ? text : "";
}

void mano_lobby_loading_panel_draw_progress(const mano_frame_t *frame,
                                            const mano_session_t *current) {
    const mano_session_context_t *context = mano_session_context(current);
    const char *title = text_or_empty(context->loading_title);
    const char *detail = text_or_empty(context->loading_detail);
    const char *sync_detail = text_or_empty(context->loading_sync_detail);
    const char *error = text_or_empty(context->loading_error);

    const float title_height =
        title[0] != '\0' ? MANO_LOADING_TITLE_LINE : 0.0F;

    const float detail_height =
        detail[0] != '\0' ? MANO_LOADING_LINE_HEIGHT : 0.0F;

    const float sync_height =
        sync_detail[0] != '\0' ? MANO_LOADING_LINE_HEIGHT : 0.0F;

    const float error_height =
        error[0] != '\0' ? MANO_LOADING_LINE_HEIGHT * 2.0F : 0.0F;

    const float height = title_height + MANO_LOADING_TRACK_GAP +
                         MANO_LOADING_TRACK_HEIGHT + MANO_LOADING_DETAIL_GAP +
                         detail_height + sync_height + error_height;

    const mano_rect_t panel = mano_lobby_panel_box(
        frame, (mano_lobby_panel_measure_t){.content_height = height,
                                            .padding = MANO_LOADING_PADDING});

    mano_lobby_panel_draw(frame, panel, 1.0F);

    const mano_rect_t content =
        mano_lobby_panel_content(panel, MANO_LOADING_PADDING);

    float top = content.y;

    if (title_height > 0.0F) {
        const mano_rect_t box = {
            .x = content.x, .y = top, .w = content.w, .h = title_height};

        const mano_text_style_t style = {
            .size = MANO_LOADING_TITLE_SIZE,
            .tint = mano_theme_body_text,
            .align = MANO_TEXT_ALIGN_CENTER,
            .line_height = title_height,
            .face = MANO_FONT_FACE_TITLE,
        };

        mano_surface_painter_draw_text(mano_frame_surfaces(frame), box, title,
                                       strlen(title), &style);

        top += title_height;
    }

    top += MANO_LOADING_TRACK_GAP;

    const mano_rect_t track = {.x = content.x,
                               .y = top,
                               .w = content.w,
                               .h = MANO_LOADING_TRACK_HEIGHT};

    mano_surface_painter_progress_bar(mano_frame_surfaces(frame), track,
                                      context->progress_shown);

    top += MANO_LOADING_TRACK_HEIGHT + MANO_LOADING_DETAIL_GAP;

    if (detail_height > 0.0F) {
        mano_screen_label_elided(
            frame,
            (mano_rect_t){
                .x = content.x, .y = top, .w = content.w, .h = detail_height},
            detail, strlen(detail), MANO_THEME_BODY_SIZE, mano_theme_secondary,
            MANO_TEXT_ALIGN_CENTER);

        top += detail_height;
    }

    if (sync_height > 0.0F) {
        mano_screen_label_elided(
            frame,
            (mano_rect_t){
                .x = content.x, .y = top, .w = content.w, .h = sync_height},
            sync_detail, strlen(sync_detail), MANO_THEME_BODY_SIZE,
            mano_theme_secondary, MANO_TEXT_ALIGN_CENTER);

        top += sync_height;
    }

    if (error_height > 0.0F) {
        const mano_text_style_t style = {
            .size = MANO_THEME_BODY_SIZE,
            .tint = mano_theme_error,
            .align = MANO_TEXT_ALIGN_CENTER,
            .line_height = MANO_LOADING_LINE_HEIGHT,
            .wrap = true,
        };

        mano_surface_painter_draw_text(
            mano_frame_surfaces(frame),
            (mano_rect_t){
                .x = content.x, .y = top, .w = content.w, .h = error_height},
            error, strlen(error), &style);
    }
}

void mano_lobby_loading_panel_draw_closed(const mano_frame_t *frame,
                                          const mano_session_t *current) {
    const char *key = mano_session_context(current)->error;
    const char *text = NULL;

    if (key != NULL && key[0] != '\0') {
        text = mano_locale_tr(mano_locale_instance(), key, strlen(key));
    }

    if (text == NULL || text[0] == '\0') {
        text = mano_locale_tr(mano_locale_instance(), "netDisconnected",
                              sizeof("netDisconnected") - 1U);
    }

    if (text == NULL) {
        text = "";
    }

    const mano_rect_t center = mano_lobby_center_area(frame);
    const float top = center.y + ((center.h - MANO_LOADING_LINE_HEIGHT) * 0.5F);

    mano_screen_label_elided(frame,
                             (mano_rect_t){.x = center.x,
                                           .y = top,
                                           .w = center.w,
                                           .h = MANO_LOADING_LINE_HEIGHT},
                             text, strlen(text), MANO_THEME_BODY_SIZE,
                             mano_theme_error, MANO_TEXT_ALIGN_CENTER);
}
