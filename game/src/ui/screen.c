#include "manotete/game/ui/screen.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/format.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_field_widget.h"
#include "manotete/game/text/utf8.h"

#define MANO_BACK_MINIMUM_WIDTH 146.0F
#define MANO_TITLE_GAP 12.0F
#define MANO_TITLE_PADDING 10.0F
#define MANO_TITLE_BAR_WIDTH 3.0F
#define MANO_TITLE_SIZE 26
#define MANO_HEADER_ACTION_HEIGHT 38.0F

float mano_image_aspect(const mano_image_t *image) {
    if (image->width <= 0 || image->height <= 0) {
        return 1.0F;
    }

    return (float)image->width / (float)image->height;
}

mano_rect_t mano_screen_page_area(const mano_frame_t *frame) {
    const mano_frame_metrics_t *metrics = mano_frame_metrics_of_const(frame);

    return (mano_rect_t){
        .x = MANO_SCREEN_PAGE_PADDING_X,
        .y = MANO_SCREEN_PAGE_PADDING_Y,
        .w = (float)mano_frame_metrics_dp_width(metrics) -
             (MANO_SCREEN_PAGE_PADDING_X * 2.0F),
        .h = (float)mano_frame_metrics_dp_height(metrics) -
             (MANO_SCREEN_PAGE_PADDING_Y * 2.0F),
    };
}

mano_rect_t mano_screen_page_body(const mano_frame_t *frame, float gap) {
    const mano_rect_t area = mano_screen_page_area(frame);

    return (mano_rect_t){
        .x = area.x,
        .y = area.y + MANO_SCREEN_HEADER_HEIGHT + gap,
        .w = area.w,
        .h = area.h - MANO_SCREEN_HEADER_HEIGHT - gap,
    };
}

mano_page_boxes_t mano_screen_page_panel_boxes(const mano_frame_t *frame,
                                               mano_page_insets_t insets) {
    const float padding = insets.padding;
    const mano_rect_t panel = mano_screen_page_body(frame, insets.gap);

    const mano_rect_t scroll =
        mano_rect_inset_uniform(panel, MANO_THEME_STROKE);

    return (mano_page_boxes_t){
        .panel = panel,
        .scroll = scroll,
        .content =
            {
                .x = scroll.x + padding,
                .y = scroll.y + padding,
                .w = scroll.w - (padding * 2.0F),
                .h = scroll.h - (padding * 2.0F),
            },
    };
}

mano_rect_t mano_screen_header_action_box(const mano_frame_t *frame,
                                          float width) {
    return (mano_rect_t){
        .x = (float)mano_frame_metrics_dp_width(
                 mano_frame_metrics_of_const(frame)) -
             MANO_SCREEN_HEADER_ACTION_MARGIN - width,
        .y = MANO_SCREEN_PAGE_PADDING_Y,
        .w = width,
        .h = MANO_HEADER_ACTION_HEIGHT,
    };
}

float mano_screen_button_width(const mano_frame_t *frame, const char *label,
                               size_t label_size,
                               mano_button_metrics_t metrics) {
    const mano_text_style_t style =
        mano_make_text_style(metrics.size, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    return mano_text_engine_measure(mano_surface_painter_text(painter), label,
                                    label_size, &style) +
           ((metrics.padding + MANO_THEME_STROKE) * 2.0F);
}

mano_rect_t mano_screen_button_box(const mano_frame_t *frame, mano_point_t at,
                                   const char *label, size_t label_size,
                                   mano_button_metrics_t metrics) {
    const float width =
        mano_screen_button_width(frame, label, label_size, metrics);

    return (mano_rect_t){.x = at.x, .y = at.y, .w = width, .h = metrics.height};
}

mano_text_result_t mano_screen_buffer_text(const char *buffer,
                                           size_t capacity) {
    const char *end = memchr(buffer, '\0', capacity);
    const size_t size = end == NULL ? capacity : (size_t)(end - buffer);
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){.status = MANO_ERR_ALLOC, .text = NULL};
    }

    memcpy(copy, buffer, size);
    copy[size] = '\0';
    return (mano_text_result_t){.status = MANO_OK, .text = copy};
}

void mano_screen_store_text(char *buffer, size_t capacity, const char *value,
                            size_t size) {
    if (capacity == 0U) {
        return;
    }

    // A cut in the middle of a code point hands the layout a dangling lead
    // byte, so truncation keeps only whole code points.
    const size_t length =
        mano_text_utf8_prefix_length(value, size, capacity - 1U);

    memcpy(buffer, value, length);
    buffer[length] = '\0';
}

void mano_screen_store_formatted(char *buffer, size_t capacity,
                                 const char *format, ...) {
    va_list args;
    va_start(args, format);
    const mano_text_result_t rendered = mano_format_render_va(format, args);
    va_end(args);

    if (rendered.status == MANO_OK && rendered.text != NULL) {
        mano_screen_store_text(buffer, capacity, rendered.text,
                               strlen(rendered.text));

        free(rendered.text);
    } else if (capacity > 0U) {
        buffer[0] = '\0';
    }
}

static bool key_pressed(const mano_frame_t *frame, uint32_t key) {
    if (mano_focus_state_blocked(mano_frame_focus_const(frame))) {
        return false;
    }

    size_t count = 0U;

    const mano_key_event_t *keys =
        mano_keyboard_input_keys(mano_frame_keys_const(frame), &count);

    for (size_t index = 0U; index < count; ++index) {
        if (!keys[index].repeat && keys[index].keycode == key) {
            return true;
        }
    }

    return false;
}

bool mano_screen_escape_pressed(const mano_frame_t *frame) {
    return key_pressed(frame, SDLK_ESCAPE) || key_pressed(frame, SDLK_AC_BACK);
}

bool mano_screen_enter_pressed(const mano_frame_t *frame) {
    return key_pressed(frame, SDLK_RETURN) || key_pressed(frame, SDLK_KP_ENTER);
}

bool mano_screen_consume_escape(const mano_frame_t *frame) {
    if (mano_focus_state_blocked(mano_frame_focus(frame))) {
        return false;
    }

    const bool escape = mano_frame_consume_key(frame, SDLK_ESCAPE);
    const bool android = mano_frame_consume_key(frame, SDLK_AC_BACK);

    return escape || android;
}

bool mano_screen_consume_enter(const mano_frame_t *frame) {
    if (mano_focus_state_blocked(mano_frame_focus(frame))) {
        return false;
    }

    const bool enter = mano_frame_consume_key(frame, SDLK_RETURN);
    const bool keypad = mano_frame_consume_key(frame, SDLK_KP_ENTER);

    return enter || keypad;
}

void mano_screen_advance_fade(const mano_frame_t *frame,
                              const mano_fade_t *value) {
    if (mano_fade_settled(value)) {
        return;
    }

    mano_fade_advance(value,
                      mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
}

void mano_screen_page_panel(const mano_frame_t *frame, mano_rect_t box) {
    const mano_panel_look_t look = {
        .face = mano_theme_panel,
        .line = mano_theme_border,
        .radius = MANO_THEME_PANEL_RADIUS,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), box, look,
                                       1.0F);
}

static mano_button_metrics_t default_button_metrics(void) {
    return (mano_button_metrics_t){
        .size = MANO_THEME_BODY_SIZE,
        .padding = 12.0F,
        .height = MANO_ROW_HEIGHT,
    };
}

bool mano_screen_draw_header_action(const mano_frame_t *frame,
                                    mano_widget_id_t id, const char *label,
                                    size_t label_size) {
    const mano_button_metrics_t metrics = default_button_metrics();

    const float width =
        mano_screen_button_width(frame, label, label_size, metrics);

    const mano_rect_t box = mano_screen_header_action_box(frame, width);

    return mano_button_widget_button(mano_frame_buttons(frame), id, box, label,
                                     label_size, NULL);
}

bool mano_screen_page_header(const mano_frame_t *frame, const char *title,
                             size_t title_size, bool back_enabled,
                             float alpha) {
    const mano_rect_t body = mano_screen_page_area(frame);
    float opacity = alpha;

    if (opacity < 0.0F) {
        opacity = 0.0F;
    } else if (opacity > 1.0F) {
        opacity = 1.0F;
    }

    const char *back = mano_locale_tr(mano_locale_instance(), "commonBack", 10);
    const size_t back_size = strlen(back);
    const mano_button_metrics_t metrics = default_button_metrics();

    float back_width =
        mano_screen_button_width(frame, back, back_size, metrics);

    if (back_width < MANO_BACK_MINIMUM_WIDTH) {
        back_width = MANO_BACK_MINIMUM_WIDTH;
    }

    const mano_rect_t back_box = {
        .x = body.x,
        .y = body.y,
        .w = back_width,
        .h = MANO_SCREEN_HEADER_HEIGHT,
    };

    const mano_button_style_t style = {
        .disabled = !back_enabled,
        .alpha = opacity,
    };

    const bool pressed = mano_button_widget_button(
        mano_frame_buttons(frame), mano_widget_key("page-back", 9), back_box,
        back, back_size, &style);

    const mano_focus_state_t *focus = mano_frame_focus_const(frame);

    if (back_enabled && mano_focus_state_interactive(focus) &&
        !mano_focus_state_blocked(focus) && mano_screen_consume_escape(frame)) {
        if (mano_focus_state_focus_id(focus) != 0U) {
            mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
            return false;
        }

        return true;
    }

    if (title_size == 0U) {
        return pressed;
    }

    const float title_left = mano_rect_right(back_box) + MANO_TITLE_GAP;

    const float text_left =
        title_left + MANO_TITLE_PADDING + MANO_TITLE_BAR_WIDTH;

    const mano_text_style_t title_style = mano_make_text_style(
        MANO_TITLE_SIZE, mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, MANO_SCREEN_HEADER_HEIGHT, MANO_FONT_FACE_TITLE);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          title, title_size,
                          (mano_rect_t){
                              .x = text_left,
                              .y = body.y,
                              .w = mano_rect_right(body) - text_left,
                              .h = MANO_SCREEN_HEADER_HEIGHT,
                          },
                          &title_style);

    return pressed;
}

float mano_screen_label(const mano_frame_t *frame, mano_rect_t box,
                        const char *text, size_t text_size, int size,
                        mano_color_t tint, mano_text_align_t align) {
    const mano_text_style_t style =
        mano_make_text_style(size, tint, align, box.h, MANO_FONT_FACE_BODY);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    return mano_text_engine_draw(
        mano_surface_painter_text(painter),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), text, text_size,
        box, &style);
}

float mano_screen_label_elided(const mano_frame_t *frame, mano_rect_t box,
                               const char *text, size_t text_size, int size,
                               mano_color_t tint, mano_text_align_t align) {
    const mano_text_style_t style =
        mano_make_text_style(size, tint, align, box.h, MANO_FONT_FACE_BODY);

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    char *shown = NULL;

    if (mano_text_engine_elide(mano_surface_painter_text(painter), text,
                               text_size, &style, box.w, MANO_TEXT_ELIDE_END,
                               &shown) != MANO_OK) {
        return 0.0F;
    }

    const float height = mano_text_engine_draw(
        mano_surface_painter_text(painter),
        mano_surface_painter_draw(mano_frame_surfaces(frame)), shown,
        strlen(shown), box, &style);

    free(shown);
    return height;
}

void mano_screen_field_label(const mano_frame_t *frame, mano_rect_t box,
                             const char *text, size_t text_size, float alpha,
                             float shift) {
    mano_color_t tint = mano_theme_secondary;

    if (alpha < 0.0F) {
        alpha = 0.0F;
    } else if (alpha > 1.0F) {
        alpha = 1.0F;
    }

    tint.a *= alpha;
    box.y += shift;

    if (text == NULL || text_size == 0U || box.w <= 0.0F) {
        return;
    }

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_SMALL_SIZE, tint, MANO_TEXT_ALIGN_LEFT,
                             box.h, MANO_FONT_FACE_BODY);

    const float measured = mano_text_engine_measure(
        mano_surface_painter_text(mano_frame_surfaces(frame)), text, text_size,
        &style);

    if (measured <= box.w) {
        mano_screen_label(frame, box, text, text_size, MANO_THEME_SMALL_SIZE,
                          tint, MANO_TEXT_ALIGN_LEFT);
    } else {
        (void)mano_screen_label_elided(frame, box, text, text_size,
                                       MANO_THEME_SMALL_SIZE, tint,
                                       MANO_TEXT_ALIGN_LEFT);
    }
}

void mano_screen_draw_image(const mano_frame_t *frame,
                            const mano_image_t *asset, mano_rect_t box,
                            mano_image_style_t style) {
    if (asset->texture == MANO_TEXTURE_NONE) {
        return;
    }

    mano_draw_list_image(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                         asset->texture, box, style, mano_image_aspect(asset));
}

mano_text_input_result_t
mano_screen_text_field(const mano_frame_t *frame, mano_widget_id_t id,
                       mano_rect_t box, const mano_text_buffer_t *text,
                       size_t max_length, float opacity,
                       mano_text_charset_t charset) {
    return mano_text_field_widget_text_input(mano_frame_text_fields(frame), id,
                                             box, text, max_length, false,
                                             opacity, charset);
}

mano_text_input_result_t
mano_screen_text_field_tinted(const mano_frame_t *frame, mano_widget_id_t id,
                              mano_rect_t box, const mano_text_buffer_t *text,
                              size_t max_length, float opacity,
                              mano_text_charset_t charset, mano_color_t tint) {
    return mano_text_field_widget_text_input_tinted(
        mano_frame_text_fields(frame), id, box, text, max_length, false,
        opacity, charset, tint);
}
