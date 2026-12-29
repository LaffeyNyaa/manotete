#include "manotete/game/ui/about_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/about/document.h"
#include "manotete/game/about/embedded_documents.h"
#include "manotete/game/ui/about.h"
#include "manotete/game/ui/screen.h"

#define MANO_ABOUT_ROW_HEIGHT 38.0F
#define MANO_ABOUT_LIST_ROW_GAP 4.0F
#define MANO_ABOUT_ROW_TEXT_PADDING 12.0F
#define MANO_ABOUT_VERSION_HEIGHT 20.0F
#define MANO_ABOUT_VERSION_GAP 12.0F
#define MANO_ABOUT_VERSION_LABEL_GAP 8.0F
#define MANO_ABOUT_DOCUMENT_TITLE_HEIGHT 30.0F
#define MANO_ABOUT_DOCUMENT_TITLE_GAP 10.0F
#define MANO_ABOUT_DOCUMENT_RULE_GAP 10.0F
#define MANO_ABOUT_DOCUMENT_RULE_WIDTH 1.0F
#define MANO_ABOUT_DOCUMENT_SPDX_GAP 16.0F
#define MANO_ABOUT_DOCUMENT_SPDX_SHARE 0.55F
#define MANO_ABOUT_BODY_LINE_GAP 3.0F
#define MANO_ABOUT_BODY_LINE_HEIGHT 27.5F
#define MANO_ABOUT_ROW_FONT 18
#define MANO_ABOUT_BODY_FONT 19
#define MANO_ABOUT_DOCUMENT_TITLE_FONT 22
#define MANO_ABOUT_DOCUMENT_SPDX_FONT 16
#define MANO_ABOUT_VERSION_FONT 16
#define MANO_ABOUT_LICENSE_ROW_CAPACITY 24U

typedef struct mano_about_license_row {
    const char *key;
    size_t key_size;
    const char *spdx;
    const char *file;
    bool markdown;
} mano_about_license_row_t;

typedef struct mano_about_license_row_order {
    size_t index[MANO_ABOUT_LICENSE_ROW_CAPACITY];
    size_t count;
} mano_about_license_row_order_t;

#define MANO_ABOUT_ROW(key_text, spdx_text, file_text, is_markdown)            \
    {.key = key_text,                                                          \
     .key_size = sizeof(key_text) - 1U,                                        \
     .spdx = spdx_text,                                                        \
     .file = file_text,                                                        \
     .markdown = is_markdown}

static const mano_about_license_row_t
    license_rows[MANO_ABOUT_LICENSE_ROW_CAPACITY] = {
        MANO_ABOUT_ROW("aboutManotete", "AGPL-3.0-or-later", "LICENSE.txt",
                       false),
        MANO_ABOUT_ROW("aboutSourceOffer", "", "SOURCE_OFFER.md", true),
        MANO_ABOUT_ROW("aboutSdl", "Zlib AND BSD-3-Clause AND SunPro",
                       "sdl.txt", false),
        MANO_ABOUT_ROW("aboutFreetype", "FTL OR GPL-2.0-or-later",
                       "freetype.txt", false),
        MANO_ABOUT_ROW("aboutZlib", "Zlib", "zlib.txt", false),
        MANO_ABOUT_ROW("aboutMiniz", "MIT", "miniz.txt", false),
        MANO_ABOUT_ROW("aboutWebp", "BSD-3-Clause", "libwebp.txt", false),
        MANO_ABOUT_ROW("aboutLibyuv", "BSD-3-Clause", "libyuv.txt", false),
        MANO_ABOUT_ROW("aboutVorbis", "BSD-3-Clause", "libvorbis.txt", false),
        MANO_ABOUT_ROW("aboutOgg", "BSD-3-Clause", "libogg.txt", false),
        MANO_ABOUT_ROW("aboutSpeexdsp", "BSD-3-Clause", "speexdsp.txt", false),
        MANO_ABOUT_ROW("aboutEnet", "MIT", "enet.txt", false),
        MANO_ABOUT_ROW("aboutCurl", "curl AND ISC", "libcurl.txt", false),
        MANO_ABOUT_ROW("aboutMbedtls", "Apache-2.0 OR GPL-2.0-or-later",
                       "mbedtls.txt", false),
        MANO_ABOUT_ROW("aboutOpenssl", "Apache-2.0", "openssl.txt", false),
        MANO_ABOUT_ROW("aboutJson", "MIT", "nlohmann-json.txt", false),
        MANO_ABOUT_ROW("aboutPicosha2", "MIT", "picosha2.txt", false),
        MANO_ABOUT_ROW("aboutCppBase64", "", "cpp-base64.txt", false),
        MANO_ABOUT_ROW("aboutUtfcpp", "BSL-1.0", "utfcpp.txt", false),
        MANO_ABOUT_ROW("aboutSpdlog", "MIT", "spdlog.txt", false),
        MANO_ABOUT_ROW("aboutStb", "MIT OR Unlicense", "stb.txt", false),
        MANO_ABOUT_ROW("aboutOcticons", "MIT", "octicons.txt", false),
        MANO_ABOUT_ROW("aboutHunyuanMt", "Apache-2.0", "hy-mt2.txt", false),
};

static mano_about_license_row_order_t visible_license_rows(void) {
    mano_about_license_row_order_t order = {.count = 0U};

    for (size_t row = 0U; row < MANO_ABOUT_LICENSE_ROW_CAPACITY; ++row) {
        const size_t file_size = strlen(license_rows[row].file);

        if (mano_about_embedded_license_present(license_rows[row].file,
                                                file_size)) {
            order.index[order.count++] = row;
        }
    }

    return order;
}

static const mano_about_license_row_t *row_at(size_t index) {
    if (index >= MANO_ABOUT_LICENSE_ROW_CAPACITY) {
        index = MANO_ABOUT_LICENSE_ROW_CAPACITY - 1U;
    }

    return &license_rows[index];
}

static float measured_document(mano_frame_t *frame, mano_about_state_t *state,
                               const char *text, size_t text_size,
                               const mano_text_style_t *style, float width) {
    if (state->document_text_width != width) {
        state->document_text_width = width;

        state->document_text_height = mano_text_engine_measure_height(
            mano_surface_painter_text(mano_frame_surfaces(frame)), text,
            text_size, style, width);
    }

    return state->document_text_height;
}

static bool draw_row(mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
                     const char *label, size_t label_size, bool selected) {
    mano_widget_state_t *widget = mano_frame_state(frame, id);
    const bool pressed = mano_widget_pressable(frame, id, box, widget, true);

    const float blend =
        mano_widget_approach_select(frame, widget, selected, MANO_HOVER_SPEED);

    const mano_state_shares_t shares = {
        .hover = widget->hover,
        .select = blend,
        .press = widget->press,
    };

    const mano_face_steps_t face_steps = {
        .rest = mano_theme_control,
        .hover = mano_theme_control_hover,
        .lit = mano_theme_selected,
        .press = mano_theme_control_press,
    };

    const mano_face_steps_t line_steps = {
        .rest = mano_theme_border,
        .hover = mano_theme_border_hover,
        .lit = mano_theme_border_strong,
        .press = mano_theme_border_press,
    };

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, box, mano_widget_face_color(face_steps, shares), radius);

    mano_draw_list_stroke(draw, box, mano_widget_face_color(line_steps, shares),
                          radius, MANO_THEME_STROKE);

    mano_text_style_t style = mano_make_text_style(
        MANO_ABOUT_ROW_FONT,
        mano_color_mix(mano_theme_body_text, mano_theme_body_text_hover, blend),
        MANO_TEXT_ALIGN_LEFT, MANO_ABOUT_ROW_HEIGHT, MANO_FONT_FACE_BODY);

    style.ellipsis = true;

    const mano_edge_insets_t inset = {
        .left = MANO_ABOUT_ROW_TEXT_PADDING,
        .top = 0.0F,
        .right = MANO_ABOUT_ROW_TEXT_PADDING,
        .bottom = 0.0F,
    };

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          draw, label, label_size, mano_rect_inset(box, inset),
                          &style);

    return pressed;
}

static void reset_text_scroll(mano_frame_t *frame, mano_about_state_t *state) {
    mano_scroll_widget_reset(mano_frame_scrolling(frame),
                             mano_widget_key("about-text", 10));

    state->text_scroll = 0.0F;
}

static void draw_version(mano_frame_t *frame, mano_rect_t box,
                         const char *version, size_t version_size) {
    const mano_text_style_t style =
        mano_make_text_style(MANO_ABOUT_VERSION_FONT, mano_theme_secondary,
                             MANO_TEXT_ALIGN_LEFT, box.h, MANO_FONT_FACE_BODY);

    const char *label =
        mano_locale_tr(mano_locale_instance(), "aboutVersion", 12);

    const size_t label_size = strlen(label);
    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(painter), label, label_size,
                          box, &style);

    const float shift =
        mano_text_engine_measure(mano_surface_painter_text(painter), label,
                                 label_size, &style) +
        MANO_ABOUT_VERSION_LABEL_GAP;

    if (box.w <= shift) {
        return;
    }

    box.x += shift;
    box.w -= shift;

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(painter), version,
                          version_size, box, &style);
}

static void update_document(mano_about_state_t *state) {
    const mano_about_license_row_order_t order = visible_license_rows();

    const size_t wanted =
        order.count == 0U ? 0U
                          : (state->selected < order.count ? state->selected
                                                           : order.count - 1U);

    if (state->document_phase == MANO_ABOUT_DOCUMENT_PHASE_OUT &&
        mano_fade_settled(&state->document_fade)) {
        state->document = wanted;
        state->document_ready = false;
        state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_IN;
        mano_fade_sync(&state->document_fade, true);
        state->document_fade.speed = 1.0F / MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS;
    } else if (wanted != state->document) {
        if (!mano_fade_visible(&state->document_fade)) {
            state->document = wanted;
            state->document_ready = false;
            state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_IN;
            mano_fade_sync(&state->document_fade, true);

            state->document_fade.speed =
                1.0F / MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS;
        } else {
            state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_OUT;
            mano_fade_sync(&state->document_fade, false);

            state->document_fade.speed =
                1.0F / MANO_ABOUT_DOCUMENT_FADE_OUT_SECONDS;
        }
    } else if (state->document_phase == MANO_ABOUT_DOCUMENT_PHASE_OUT) {
        state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_IN;
        mano_fade_sync(&state->document_fade, true);
        state->document_fade.speed = 1.0F / MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS;
    }

    if (state->document_phase == MANO_ABOUT_DOCUMENT_PHASE_IN &&
        mano_fade_settled(&state->document_fade)) {
        state->document_phase = MANO_ABOUT_DOCUMENT_PHASE_NONE;
    }
}

static void build_document(mano_about_state_t *state) {
    const mano_about_license_row_order_t order = visible_license_rows();

    if (order.count == 0U) {
        mano_about_state_set_document_text(state, "", 0U);
        state->document_ready = true;
        return;
    }

    const mano_about_license_row_t *row = row_at(order.index[state->document]);
    size_t body_size = 0U;

    const char *body = mano_about_embedded_documents_license_text(
        row->file, strlen(row->file), &body_size);

    if (body == NULL) {
        body = "";
        body_size = 0U;
    }

    const mano_text_result_t formatted =
        row->markdown ? mano_about_format_markdown(body, body_size)
                      : mano_about_format_license(body, body_size);

    if (formatted.status == MANO_OK && formatted.text != NULL) {
        mano_about_state_set_document_text(state, formatted.text,
                                           strlen(formatted.text));

        free(formatted.text);
    } else {
        mano_about_state_set_document_text(state, body, body_size);
    }

    state->document_ready = true;
}

static void draw_document_header(mano_frame_t *frame, mano_rect_t box,
                                 mano_about_document_header_text_t text,
                                 float alpha) {
    const size_t name_size = text.name_size;
    const size_t spdx_size = text.spdx_size;

    const mano_color_t text_tint =
        mano_color_scaled_alpha(mano_theme_body_text, alpha);

    const mano_color_t spdx_tint =
        mano_color_scaled_alpha(mano_theme_secondary, alpha);

    mano_text_style_t name_style =
        mano_make_text_style(MANO_ABOUT_DOCUMENT_TITLE_FONT, text_tint,
                             MANO_TEXT_ALIGN_LEFT, box.h, MANO_FONT_FACE_TITLE);

    name_style.ellipsis = true;

    mano_text_style_t spdx_style =
        mano_make_text_style(MANO_ABOUT_DOCUMENT_SPDX_FONT, spdx_tint,
                             MANO_TEXT_ALIGN_RIGHT, box.h, MANO_FONT_FACE_BODY);

    spdx_style.ellipsis = true;

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);

    const float spdx_width =
        spdx_size == 0U
            ? 0.0F
            : fminf(mano_text_engine_measure(mano_surface_painter_text(painter),
                                             text.spdx, spdx_size, &spdx_style),
                    box.w * MANO_ABOUT_DOCUMENT_SPDX_SHARE);

    const float gap = spdx_width > 0.0F ? MANO_ABOUT_DOCUMENT_SPDX_GAP : 0.0F;
    const float name_width = fmaxf(box.w - spdx_width - gap, 0.0F);

    mano_text_engine_draw(
        mano_surface_painter_text(painter), mano_surface_painter_draw(painter),
        text.name, name_size,
        (mano_rect_t){.x = box.x, .y = box.y, .w = name_width, .h = box.h},
        &name_style);

    if (spdx_width <= 0.0F) {
        return;
    }

    const mano_rect_t spdx_box = {
        .x = box.x + name_width + gap,
        .y = box.y,
        .w = spdx_width,
        .h = box.h,
    };

    mano_text_engine_draw(mano_surface_painter_text(painter),
                          mano_surface_painter_draw(painter), text.spdx,
                          spdx_size, spdx_box, &spdx_style);
}

static void draw_document_body(mano_frame_t *frame, mano_rect_t box,
                               mano_about_state_t *state, float alpha) {
    const char *text = state->document_text != NULL ? state->document_text : "";
    const size_t text_size = strlen(text);

    mano_text_style_t style = mano_make_text_style(
        MANO_ABOUT_BODY_FONT,
        mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, MANO_ABOUT_BODY_LINE_HEIGHT, MANO_FONT_FACE_BODY);

    style.wrap = true;
    style.line_gap = MANO_ABOUT_BODY_LINE_GAP;

    // A column only pays for its bar once the text actually scrolls it, so a
    // short document wraps at the full width and the width stays stable.
    float width = fmaxf(1.0F, box.w);

    float height =
        measured_document(frame, state, text, text_size, &style, width);

    if (mano_scrolls(box, height)) {
        const float scrolled_width = fmaxf(1.0F, box.w - MANO_SCROLL_GUTTER);

        height = measured_document(frame, state, text, text_size, &style,
                                   scrolled_width);

        width = scrolled_width;
    }

    const mano_widget_id_t id = mano_widget_key("about-text", 10);

    state->text_scroll =
        mano_scroll_widget_area(mano_frame_scrolling(frame), id, box, height);

    if (alpha > 0.0F) {
        const mano_rect_t text_box = {
            .x = box.x,
            .y = box.y - state->text_scroll,
            .w = width,
            .h = height,
        };

        mano_text_engine_draw(
            mano_surface_painter_text(mano_frame_surfaces(frame)),
            mano_surface_painter_draw(mano_frame_surfaces(frame)), text,
            text_size, text_box, &style);
    }

    const mano_scroll_view_t view = {.content_height = height,
                                     .offset = state->text_scroll};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), id, box, view,
                                alpha);
}

void mano_about_page_draw_license_list(mano_frame_t *frame,
                                       mano_about_state_t *state,
                                       mano_rect_t area, const char *version,
                                       size_t version_size) {
    const mano_about_license_row_order_t order = visible_license_rows();
    const size_t count = order.count;

    if (state->selected >= count) {
        state->selected = 0U;
    }

    const float pitch = MANO_ABOUT_ROW_HEIGHT + MANO_ABOUT_LIST_ROW_GAP;

    const mano_rect_t list_region = {
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = fmaxf(0.0F, mano_rect_bottom(area) - MANO_ABOUT_VERSION_HEIGHT -
                             MANO_ABOUT_VERSION_GAP - area.y),
    };

    const float list_height = ((float)count * pitch) - MANO_ABOUT_LIST_ROW_GAP;
    const mano_widget_id_t id = mano_widget_key("about-list", 10);

    state->list_scroll = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 id, list_region, list_height);

    const float list_width =
        mano_scroll_content_width(list_region, list_height);

    for (size_t index = 0U; index < count; ++index) {
        const mano_rect_t row = {
            .x = list_region.x,
            .y = list_region.y - state->list_scroll + ((float)index * pitch),
            .w = list_width,
            .h = MANO_ABOUT_ROW_HEIGHT,
        };

        if (mano_rect_bottom(row) < list_region.y ||
            row.y > mano_rect_bottom(list_region)) {
            continue;
        }

        const mano_about_license_row_t *entry = row_at(order.index[index]);

        const char *label =
            mano_locale_tr(mano_locale_instance(), entry->key, entry->key_size);

        if (draw_row(frame, mano_widget_key_index("about-row", 9, index), row,
                     label, strlen(label), index == state->selected)) {
            state->selected = index;
        }
    }

    const mano_scroll_view_t view = {.content_height = list_height,
                                     .offset = state->list_scroll};

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), id, list_region,
                                view, 1.0F);

    draw_version(
        frame,
        (mano_rect_t){.x = area.x,
                      .y = mano_rect_bottom(area) - MANO_ABOUT_VERSION_HEIGHT,
                      .w = list_width,
                      .h = MANO_ABOUT_VERSION_HEIGHT},
        version, version_size);
}

void mano_about_page_draw_document(mano_frame_t *frame,
                                   mano_about_state_t *state,
                                   mano_rect_t area) {
    mano_screen_advance_fade(frame, &state->document_fade);
    update_document(state);

    if (!state->document_ready) {
        build_document(state);
        reset_text_scroll(frame, state);
    }

    const float alpha = mano_fade_alpha(&state->document_fade);
    const mano_about_license_row_order_t order = visible_license_rows();

    const mano_about_license_row_t *row =
        row_at(order.count == 0U ? 0U : order.index[state->document]);

    const char *name =
        mano_locale_tr(mano_locale_instance(), row->key, row->key_size);

    const char *spdx = row->spdx;

    const mano_rect_t title_box = {
        .x = area.x,
        .y = area.y,
        .w = area.w,
        .h = MANO_ABOUT_DOCUMENT_TITLE_HEIGHT,
    };

    const mano_about_document_header_text_t header = {
        .name = name,
        .name_size = strlen(name),
        .spdx = spdx,
        .spdx_size = strlen(spdx),
    };

    draw_document_header(frame, title_box, header, alpha);

    const float rule_y =
        mano_rect_bottom(title_box) + MANO_ABOUT_DOCUMENT_RULE_GAP;

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        (mano_rect_t){.x = area.x,
                                      .y = rule_y,
                                      .w = area.w,
                                      .h = MANO_ABOUT_DOCUMENT_RULE_WIDTH},
                        mano_color_scaled_alpha(mano_theme_border, alpha));

    const float body_top =
        rule_y + MANO_ABOUT_DOCUMENT_RULE_WIDTH + MANO_ABOUT_DOCUMENT_TITLE_GAP;

    const mano_rect_t document_region = {
        .x = area.x,
        .y = body_top,
        .w = area.w,
        .h = fmaxf(0.0F, mano_rect_bottom(area) - body_top),
    };

    draw_document_body(frame, document_region, state, alpha);
}
