#include "manotete/game/ui/overlay_drawer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/input_block.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"

#define MANO_OVERLAY_HUD_MARGIN 16.0F
#define MANO_OVERLAY_HUD_TOP 18.0F
#define MANO_OVERLAY_HUD_WIDTH 240.0F
#define MANO_OVERLAY_PANEL_WIDTH 380.0F
#define MANO_OVERLAY_TEXT_LINE 24.0F
#define MANO_OVERLAY_BUTTONS_GAP 16.0F
#define MANO_OVERLAY_TRACK_GAP 12.0F
#define MANO_OVERLAY_TRACK_HEIGHT 26.0F
#define MANO_OVERLAY_FLOW_SPEED 0.65F
#define MANO_OVERLAY_FLOW_FRACTION 0.3F

static float mano_overlay_modal_height(float body_height) {
    return MANO_FORM_DIALOG_CONTENT_TOP + body_height +
           MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;
}

void mano_overlay_drawer_draw_hud(const mano_game_t *game,
                                  const mano_overlay_state_t *state) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));

    mano_fade_sync(&state->hud_fade, mano_game_settings_const(game)->show_fps);
    mano_screen_advance_fade(frame, &state->hud_fade);

    if (!mano_fade_visible(&state->hud_fade)) {
        return;
    }

    const int fps = (int)lroundf(*mano_game_fps(game));

    const mano_text_result_t text =
        mano_locale_format(mano_locale_instance(), "hudFps", fps);

    if (text.status != MANO_OK) {
        return;
    }

    const mano_rect_t box = {
        .x = (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame)) -
             MANO_OVERLAY_HUD_MARGIN - MANO_OVERLAY_HUD_WIDTH,
        .y = MANO_OVERLAY_HUD_TOP,
        .w = MANO_OVERLAY_HUD_WIDTH,
        .h = (float)MANO_THEME_BODY_SIZE * 1.3F,
    };

    mano_screen_label(
        frame, box, text.text, strlen(text.text), MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, state->hud_fade.current),
        MANO_TEXT_ALIGN_RIGHT);

    free(text.text);
}

void mano_overlay_drawer_draw_busy(const mano_game_t *game,
                                   const mano_overlay_state_t *state) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const bool exporting = state->busy_exporting;

    const char *title = mano_locale_tr(
        mano_locale_instance(), exporting ? "exportingTitle" : "importingTitle",
        exporting ? sizeof("exportingTitle") - 1U
                  : sizeof("importingTitle") - 1U);

    const char *hint = mano_locale_tr(
        mano_locale_instance(), exporting ? "exportingHint" : "importingHint",
        exporting ? sizeof("exportingHint") - 1U
                  : sizeof("importingHint") - 1U);

    const size_t hint_size = hint == NULL ? 0U : strlen(hint);

    const float body = MANO_OVERLAY_TEXT_LINE + MANO_OVERLAY_TRACK_GAP +
                       MANO_OVERLAY_TRACK_HEIGHT;

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = MANO_OVERLAY_PANEL_WIDTH,
                              .height = mano_overlay_modal_height(body),
                              .margin = MANO_MODAL_MARGIN},
        title, title == NULL ? 0U : strlen(title), state->busy.current, true);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);

    const mano_rect_t text_box = {
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = MANO_OVERLAY_TEXT_LINE,
    };

    mano_screen_label(frame, text_box, hint, hint_size, MANO_THEME_BODY_SIZE,
                      mano_color_scaled_alpha(mano_theme_body_text, alpha),
                      MANO_TEXT_ALIGN_LEFT);

    const mano_rect_t track = {
        .x = content.x,
        .y = content.y + MANO_OVERLAY_TEXT_LINE + MANO_OVERLAY_TRACK_GAP,
        .w = content.w,
        .h = MANO_OVERLAY_TRACK_HEIGHT,
    };

    const mano_corners_t radius = mano_uniform_corners(MANO_THEME_INPUT_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, track, mano_color_scaled_alpha(mano_theme_input, alpha), radius);

    mano_draw_list_stroke(draw, track,
                          mano_color_scaled_alpha(mano_theme_border, alpha),
                          radius, MANO_THEME_STROKE);

    float *phase = mano_game_import_phase(game);

    if (phase != NULL) {
        *phase = fmodf(
            *phase + (mano_frame_metrics_dt(mano_frame_metrics_of(frame)) *
                      MANO_OVERLAY_FLOW_SPEED),
            1.0F);
    }

    const float sweep =
        1.0F - fabsf(1.0F - (2.0F * (phase == NULL ? 0.0F : *phase)));

    const float bar_width = track.w * MANO_OVERLAY_FLOW_FRACTION;

    const mano_rect_t bar = {
        .x = track.x + (sweep * (track.w - bar_width)),
        .y = track.y,
        .w = bar_width,
        .h = track.h,
    };

    mano_draw_list_push_clip(draw, track);

    mano_draw_list_fill_rounded(
        draw, bar, mano_color_scaled_alpha(mano_theme_blue, alpha), radius);

    mano_draw_list_pop_clip(draw);

    mano_dialog_window_destroy(shell);
}

void mano_overlay_drawer_draw_error_text(const mano_frame_t *frame,
                                         const mano_overlay_state_t *state,
                                         mano_rect_t content,
                                         const mano_text_style_t *style,
                                         float *text_width, float *text_height,
                                         float alpha) {
    const char *message =
        state->error_message == NULL ? "" : state->error_message;

    const size_t message_size = strlen(message);

    if (content.w != *text_width) {
        *text_width = fmaxf(1.0F, content.w);

        *text_height = mano_text_engine_measure_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), message,
            message_size, style, *text_width);
    }

    /* The footer stays pinned to the panel's bottom edge and the message
       scrolls above it, so a message longer than the viewport never pushes the
       OK button off screen. */
    const mano_rect_t text_area = {
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = fmaxf(0.0F, mano_rect_bottom(content) -
                             MANO_THEME_MODAL_FOOTER_HEIGHT -
                             MANO_OVERLAY_BUTTONS_GAP - content.y),
    };

    if (mano_scrolls(text_area, *text_height)) {
        *text_width = mano_scroll_content_width(text_area, *text_height);

        *text_height = mano_text_engine_measure_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), message,
            message_size, style, *text_width);
    }

    const mano_widget_id_t scroll_id = mano_widget_key(
        "overlay-error-text", sizeof("overlay-error-text") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, text_area, *text_height);

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          message, message_size,
                          (mano_rect_t){.x = text_area.x,
                                        .y = text_area.y - offset,
                                        .w = *text_width,
                                        .h = *text_height},
                          style);

    mano_scroll_widget_area_end(
        mano_frame_scrolling(frame), scroll_id, text_area,
        (mano_scroll_view_t){.content_height = *text_height, .offset = offset},
        alpha);
}

void mano_overlay_drawer_draw_error_button(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_rect_t content,
                                           bool interactive, float alpha) {
    const mano_rect_t button_box = {
        .x = content.x,
        .y = mano_rect_bottom(content) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        .w = content.w,
        .h = MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    const mano_button_style_t button = {.alpha = alpha};

    mano_input_block_t *scope =
        mano_input_block_create_interactive(frame, true);

    const char *label = mano_locale_tr(mano_locale_instance(), "commonOk",
                                       sizeof("commonOk") - 1U);

    const bool activated =
        mano_button_widget_button(
            mano_frame_buttons(frame),
            mano_widget_key("import-ok", sizeof("import-ok") - 1U), button_box,
            label, label == NULL ? 0U : strlen(label), &button) ||
        (interactive && (mano_screen_enter_pressed(frame) ||
                         mano_screen_escape_pressed(frame)));

    mano_input_block_destroy(scope);

    if (activated) {
        mano_dialog_host_set_error_open(mano_game_dialogs(game), false);
    }
}

void mano_overlay_drawer_draw_error(const mano_game_t *game,
                                    const mano_overlay_state_t *state,
                                    bool interactive) {
    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    const float inset = MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;
    const float footer_height = MANO_THEME_MODAL_FOOTER_HEIGHT;

    const float probe_width = fmaxf(
        1.0F,
        fminf(MANO_OVERLAY_PANEL_WIDTH,
              (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame)) -
                  (MANO_MODAL_MARGIN * 2.0F)) -
            (inset * 2.0F));

    mano_text_style_t style = mano_make_text_style(
        MANO_THEME_BODY_SIZE,
        mano_color_scaled_alpha(mano_theme_error,
                                mano_modal_alpha(state->error.current)),
        MANO_TEXT_ALIGN_LEFT, MANO_OVERLAY_TEXT_LINE, MANO_FONT_FACE_BODY);

    style.wrap = true;

    float text_width = probe_width;

    const char *message =
        state->error_message == NULL ? "" : state->error_message;

    float text_height = mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), message,
        strlen(message), &style, text_width);

    const float body = text_height + MANO_OVERLAY_BUTTONS_GAP + footer_height;

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = MANO_OVERLAY_PANEL_WIDTH,
                              .height = mano_overlay_modal_height(body),
                              .margin = MANO_MODAL_MARGIN},
        state->error_title,
        state->error_title == NULL ? 0U : strlen(state->error_title),
        state->error.current, interactive);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);

    mano_overlay_drawer_draw_error_text(frame, state, content, &style,
                                        &text_width, &text_height, alpha);

    mano_overlay_drawer_draw_error_button(game, frame, content, interactive,
                                          alpha);

    mano_dialog_window_destroy(shell);
}
