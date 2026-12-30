#include "manotete/game/ui/card_dialog_drawer.h"

#include <math.h>
#include <stddef.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/screen.h"

#define DIALOG_PANEL_WIDTH 460.0F
#define DIALOG_TEXT_GAP 8.0F
#define DIALOG_FOOTER_GAP 16.0F
#define DIALOG_PADDING 16.0F
#define DIALOG_CONTENT_TOP 52.0F

static mano_text_style_t dialog_text_style(void) {
    mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 24.0F, MANO_FONT_FACE_BODY);

    style.wrap = true;
    return style;
}

static float scroll_content_width(mano_rect_t view, float content_height) {
    return content_height > view.h ? view.w - 10.0F : view.w;
}

float mano_card_dialog_drawer_panel_height(mano_frame_t *frame,
                                           const char *text, size_t text_size) {
    const float inset = DIALOG_PADDING + MANO_THEME_STROKE;
    const float content_width = DIALOG_PANEL_WIDTH - (inset * 2.0F);
    const mano_text_style_t style = dialog_text_style();

    const float text_height = mano_text_engine_measure_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), text, text_size,
        &style, content_width);

    return DIALOG_CONTENT_TOP + DIALOG_TEXT_GAP + text_height +
           DIALOG_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT + inset;
}

void mano_card_dialog_drawer_draw_body(
    mano_frame_t *frame, mano_rect_t content, const char *text,
    size_t text_size, const mano_card_dialog_body_fade_t *fade) {
    mano_text_style_t style = dialog_text_style();
    style.tint = mano_color_scaled_alpha(style.tint, fade->text_alpha);

    mano_rect_t view;
    view.x = content.x;
    view.y = content.y;
    view.w = content.w;

    view.h = fmaxf(0.0F, content.h - DIALOG_FOOTER_GAP -
                             MANO_THEME_MODAL_FOOTER_HEIGHT);

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const float measured = mano_text_engine_measure_height(
        engine, text, text_size, &style, view.w);

    const float text_width =
        scroll_content_width(view, DIALOG_TEXT_GAP + measured);

    const float text_height =
        text_width < view.w ? mano_text_engine_measure_height(
                                  engine, text, text_size, &style, text_width)
                            : measured;

    const float content_height = DIALOG_TEXT_GAP + text_height;

    const mano_widget_id_t scroll_id = mano_widget_key(
        "panel-dialog-scroll", sizeof("panel-dialog-scroll") - 1U);

    const float offset = mano_scroll_widget_area(
        mano_frame_scrolling(frame), scroll_id, view, content_height);

    mano_rect_t text_box;
    text_box.x = view.x;
    text_box.y = view.y + DIALOG_TEXT_GAP - offset;
    text_box.w = text_width;
    text_box.h = text_height;

    mano_text_engine_draw(engine,
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          text, text_size, text_box, &style);

    const mano_scroll_view_t scroll_view = {content_height, offset};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, view,
                                scroll_view, fade->control_opacity);
}

mano_card_dialog_action_t mano_card_dialog_drawer_draw_footer(
    mano_frame_t *frame, const mano_card_dialog_copy_t *copy,
    mano_rect_t footer, bool interactive, bool cancel, float opacity) {
    const mano_widget_id_t confirm_id =
        mano_widget_key("panel-dialog-confirm", 20);

    const mano_widget_id_t cancel_id =
        mano_widget_key("panel-dialog-cancel", 19);

    if (!cancel) {
        mano_button_style_t style;
        style.primary = true;
        style.danger = copy->danger;
        style.disabled = false;
        style.font_size = 0;
        style.align = MANO_TEXT_ALIGN_CENTER;
        style.alpha = opacity;
        style.face_alpha = 1.0F;

        const bool pressed = mano_button_widget_button(
            mano_frame_buttons(frame), confirm_id, footer, copy->confirm,
            copy->confirm_size, &style);

        if (interactive && mano_screen_enter_pressed(frame)) {
            return MANO_CARD_DIALOG_ACTION_CONFIRM;
        }

        if (interactive && mano_screen_escape_pressed(frame)) {
            return MANO_CARD_DIALOG_ACTION_CANCEL;
        }

        return pressed ? MANO_CARD_DIALOG_ACTION_CONFIRM
                       : MANO_CARD_DIALOG_ACTION_NONE;
    }

    const float gap = 12.0F;
    const float button_width = (footer.w - gap) * 0.5F;
    mano_rect_t confirm_box = footer;
    confirm_box.w = button_width;
    mano_rect_t cancel_box = footer;
    cancel_box.x = footer.x + button_width + gap;
    cancel_box.w = button_width;

    mano_button_style_t confirm_style;
    confirm_style.primary = true;
    confirm_style.danger = copy->danger;
    confirm_style.disabled = false;
    confirm_style.font_size = 0;
    confirm_style.align = MANO_TEXT_ALIGN_CENTER;
    confirm_style.alpha = opacity;
    confirm_style.face_alpha = 1.0F;

    mano_button_style_t cancel_style = confirm_style;
    cancel_style.primary = false;
    cancel_style.danger = false;

    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const bool confirmed = mano_button_widget_button(
        mano_frame_buttons(frame), confirm_id, confirm_box, copy->confirm,
        copy->confirm_size, &confirm_style);

    const bool canceled = mano_button_widget_button(
        mano_frame_buttons(frame), cancel_id, cancel_box, cancel_label,
        cancel_label != NULL ? strlen(cancel_label) : 0, &cancel_style);

    if (interactive && mano_screen_enter_pressed(frame)) {
        return MANO_CARD_DIALOG_ACTION_CONFIRM;
    }

    if (interactive && mano_screen_escape_pressed(frame)) {
        return MANO_CARD_DIALOG_ACTION_CANCEL;
    }

    if (confirmed) {
        return MANO_CARD_DIALOG_ACTION_CONFIRM;
    }

    return canceled ? MANO_CARD_DIALOG_ACTION_CANCEL
                    : MANO_CARD_DIALOG_ACTION_NONE;
}

mano_card_dialog_action_t mano_card_dialog_drawer_draw_dialog(
    mano_frame_t *frame, float opacity, bool interactive,
    const mano_card_dialog_copy_t *copy, bool cancel) {
    const float height = mano_card_dialog_drawer_panel_height(frame, copy->text,
                                                              copy->text_size);

    const mano_panel_request_t request = {DIALOG_PANEL_WIDTH, height,
                                          MANO_SCREEN_PAGE_PADDING_Y};

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    const mano_rect_t panel = mano_panel_box(viewport, request);

    const float alpha = mano_modal_alpha(opacity);
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_surface_painter_modal_backdrop(painter, alpha);

    const mano_panel_look_t look = {mano_theme_dialog, mano_theme_border_strong,
                                    MANO_THEME_PANEL_RADIUS};

    mano_surface_painter_panel_surface(painter, panel, look, alpha);

    const mano_rect_t title_box = {
        panel.x + DIALOG_PADDING,
        panel.y + 8.0F,
        panel.w - (DIALOG_PADDING * 2.0F),
        32.0F,
    };

    const mano_text_style_t title_style = mano_make_text_style(
        MANO_THEME_TITLE_SIZE,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_TITLE);

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(painter), copy->title,
                          copy->title_size, title_box, &title_style);

    mano_surface_painter_divider_h(
        painter,
        (mano_point_t){panel.x + DIALOG_PADDING, title_box.y + title_box.h},
        panel.w - (DIALOG_PADDING * 2.0F),
        mano_color_scaled_alpha(mano_theme_border, alpha), alpha);

    const float inset = DIALOG_PADDING + MANO_THEME_STROKE;

    const mano_rect_t content = {
        panel.x + inset,
        panel.y + DIALOG_CONTENT_TOP,
        panel.w - (inset * 2.0F),
        panel.h - DIALOG_CONTENT_TOP - inset,
    };

    const mano_card_dialog_body_fade_t fade = {alpha, opacity};

    mano_card_dialog_drawer_draw_body(frame, content, copy->text,
                                      copy->text_size, &fade);

    const mano_rect_t footer = {
        content.x,
        mano_rect_bottom(content) - MANO_THEME_MODAL_FOOTER_HEIGHT,
        content.w,
        MANO_THEME_MODAL_FOOTER_HEIGHT,
    };

    return mano_card_dialog_drawer_draw_footer(frame, copy, footer, interactive,
                                               cancel, opacity);
}
