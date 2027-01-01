#include "manotete/game/ui/dialog_prompt.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

#define DIALOG_PANEL_WIDTH 460.0F
#define DIALOG_TEXT_GAP 8.0F
#define DIALOG_FOOTER_GAP 8.0F

static const float DIALOG_INSET = MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

static mano_text_style_t dialog_text_style(void) {
    mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 24.0F, MANO_FONT_FACE_BODY);

    style.wrap = true;
    return style;
}

float mano_dialog_prompt_height(const mano_frame_t *frame, const char *text,
                                size_t text_size) {
    const float content_width = DIALOG_PANEL_WIDTH - (DIALOG_INSET * 2.0F);
    const mano_text_style_t style = dialog_text_style();

    const float text_height = mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), text, text_size,
        &style, content_width);

    return MANO_FORM_DIALOG_CONTENT_TOP + DIALOG_TEXT_GAP + text_height +
           DIALOG_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT + DIALOG_INSET;
}

static void draw_prompt_body(mano_frame_t *frame, mano_rect_t view,
                             const char *text, size_t text_size, float alpha,
                             float opacity) {
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_text_engine_t *engine = mano_surface_painter_text(painter);

    mano_text_style_t style = dialog_text_style();
    style.tint = mano_color_scaled_alpha(style.tint, alpha);

    const float measured = mano_text_engine_measure_height(
        engine, text, text_size, &style, view.w);

    const float text_width =
        mano_scroll_content_width(view, DIALOG_TEXT_GAP + measured);

    const float text_height =
        text_width < view.w ? mano_text_engine_measure_height(
                                  engine, text, text_size, &style, text_width)
                            : measured;

    const float content_height = DIALOG_TEXT_GAP + text_height;

    const mano_widget_id_t scroll_id = mano_widget_key(
        "panel-dialog-scroll", sizeof("panel-dialog-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, view, content_height);

    const mano_rect_t text_box = {
        .x = view.x,
        .y = view.y + DIALOG_TEXT_GAP - offset,
        .w = text_width,
        .h = text_height,
    };

    mano_text_engine_draw(engine, mano_surface_painter_draw(painter), text,
                          text_size, text_box, &style);

    const mano_scroll_view_t scroll_view = {content_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, view,
                                scroll_view, opacity);
}

mano_dialog_action_t
mano_dialog_prompt_draw(const mano_frame_t *frame, float opacity, bool ready,
                        const mano_dialog_prompt_t *prompt) {
    if (frame == NULL || prompt == NULL) {
        return MANO_DIALOG_ACTION_NONE;
    }

    const char *text = prompt->text != NULL ? prompt->text : "";
    const size_t text_size = prompt->text != NULL ? prompt->text_size : 0U;

    const float height = mano_dialog_prompt_height(frame, text, text_size);

    const mano_dialog_shape_t shape = {DIALOG_PANEL_WIDTH, height,
                                       MANO_SCREEN_PAGE_PADDING_Y};

    mano_dialog_window_t *window = mano_dialog_window_create(
        frame, shape, prompt->title, prompt->title_size, opacity, ready);

    if (window == NULL) {
        return MANO_DIALOG_ACTION_NONE;
    }

    const float alpha = mano_dialog_window_alpha(window);
    const bool open = mano_dialog_window_ready(window);
    const mano_rect_t content = mano_dialog_window_content(window);
    const mano_rect_t footer = mano_dialog_window_footer_box(window);

    const mano_rect_t view = {
        .x = content.x,
        .y = content.y,
        .w = content.w,
        .h = fmaxf(0.0F, content.h - DIALOG_FOOTER_GAP -
                             MANO_THEME_MODAL_FOOTER_HEIGHT),
    };

    draw_prompt_body(frame, view, text, text_size, alpha, opacity);

    const char *cancel_label =
        prompt->cancel
            ? mano_locale_tr(mano_locale_instance(), "commonCancel", 12)
            : NULL;

    const mano_dialog_labels_t labels = {
        .confirm = prompt->confirm,
        .confirm_size = prompt->confirm_size,
        .cancel = cancel_label,
        .cancel_size = cancel_label != NULL ? strlen(cancel_label) : 0U,
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_danger = prompt->danger,
        .confirm_enabled = !prompt->confirm_disabled,
        .opacity = opacity,
    };

    mano_dialog_action_t action =
        mano_form_dialog_footer(frame, footer, labels, look,
                                mano_widget_key("panel-dialog-confirm", 20),
                                mano_widget_key("panel-dialog-cancel", 19));

    if (open && !prompt->confirm_disabled && mano_screen_consume_enter(frame)) {
        action = MANO_DIALOG_ACTION_CONFIRM;
    } else if (open && mano_screen_consume_escape(frame)) {
        action = MANO_DIALOG_ACTION_CANCEL;
    }

    mano_dialog_window_destroy(window);
    return action;
}
