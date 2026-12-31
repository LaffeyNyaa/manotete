#include "manotete/game/ui/cards.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/game/ui/dialog_prompt.h"
#include "manotete/game/ui/screen.h"

#define CARD_LOADING_PADDING 24.0F

mano_card_grid_layout_t
mano_cards_measure_grid(mano_rect_t area, size_t count, bool plus,
                        const mano_card_grid_style_t *style) {
    mano_card_grid_layout_t layout = {1, 0, 0.0F};
    const float stride = style->width + style->gap;

    if (stride > 0.0F) {
        const float columns = floorf((area.w + style->gap) / stride);
        layout.columns = columns > 1.0F ? (size_t)columns : 1;
    }

    const size_t total = count + (plus ? 1U : 0U);
    layout.rows = (total + layout.columns - 1) / layout.columns;
    layout.height = (float)layout.rows * (style->height + style->gap);
    return layout;
}

mano_card_grid_fit_t
mano_cards_fit_scrolled_grid(mano_rect_t scroll, float horizontal_inset,
                             size_t count, bool plus,
                             const mano_card_grid_style_t *style) {
    const float inset = horizontal_inset > 0.0F ? horizontal_inset : 0.0F;
    const float full_width = scroll.w - (inset * 2.0F);
    const float content_width = full_width > 0.0F ? full_width : 0.0F;

    const mano_rect_t probe_area = {0.0F, 0.0F, content_width, 0.0F};

    const mano_card_grid_layout_t probe =
        mano_cards_measure_grid(probe_area, count, plus, style);

    // The second pass only differs when the grid overflows: then the region
    // yields the scrollbar gutter and the wrapped layout is measured again.
    const float scrolled_width =
        mano_scroll_content_width(scroll, probe.height) - (inset * 2.0F);
    const float width = scrolled_width > 0.0F ? scrolled_width : 0.0F;

    mano_card_grid_fit_t fit;
    fit.width = width;
    fit.layout =
        width < content_width
            ? mano_cards_measure_grid((mano_rect_t){0.0F, 0.0F, width, 0.0F},
                                      count, plus, style)
            : probe;
    return fit;
}

mano_card_view_t mano_card_view_defaults(void) {
    const mano_card_view_t defaults = MANO_CARD_VIEW_INIT;
    mano_card_view_t view = defaults;
    view.name_tint = mano_theme_body_text;
    return view;
}

bool mano_cards_key_equal(const char *left, size_t left_size, const char *right,
                          size_t right_size) {
    return left != NULL && right != NULL && left_size > 0U &&
           left_size == right_size && memcmp(left, right, left_size) == 0;
}

const char *mano_cards_identity(const mano_card_view_t *card, char *buffer,
                                size_t capacity, size_t index,
                                size_t *out_size) {
    if (card->key != NULL && card->key_size > 0U) {
        *out_size = card->key_size;
        return card->key;
    }

    if (card->name != NULL && card->name_size > 0U) {
        *out_size = card->name_size;
        return card->name;
    }

    // A control byte no stored id or name starts with keeps the placeholder
    // clear of real identities, while still owning its own slot.
    const int written = snprintf(buffer, capacity, "\x02%zu", index);
    *out_size =
        written > 0 && (size_t)written < capacity ? (size_t)written : 0U;
    return buffer;
}

float mano_cards_transition(float elapsed, float duration) {
    if (duration <= 0.0F) {
        return 1.0F;
    }

    return mano_anim_smoothstep(elapsed / duration);
}

mano_rect_t mano_cards_glide_box(mano_rect_t from, mano_rect_t to,
                                 float progress) {
    const float eased = mano_anim_smoothstep(progress);
    const mano_rect_t box = {
        .x = from.x + ((to.x - from.x) * eased),
        .y = from.y + ((to.y - from.y) * eased),
        .w = from.w + ((to.w - from.w) * eased),
        .h = from.h + ((to.h - from.h) * eased),
    };
    return box;
}

mano_rect_t mano_cards_scale_box(mano_rect_t box, float scale) {
    const float safe = scale > 0.0F ? scale : 0.0F;
    const float width = box.w * safe;
    const float height = box.h * safe;
    const mano_rect_t scaled = {
        .x = box.x + ((box.w - width) * 0.5F),
        .y = box.y + ((box.h - height) * 0.5F),
        .w = width,
        .h = height,
    };
    return scaled;
}

mano_rect_t mano_cards_loading_box(mano_rect_t area, float line_height) {
    const float width = area.w - (CARD_LOADING_PADDING * 2.0F);

    return (mano_rect_t){
        .x = area.x + CARD_LOADING_PADDING,
        .y = area.y + CARD_LOADING_PADDING,
        .w = width > 0.0F ? width : 0.0F,
        .h = line_height,
    };
}

void mano_cards_draw_loading(mano_frame_t *frame, mano_rect_t area) {
    const char *label =
        mano_locale_tr(mano_locale_instance(), "loadingTitle", 12);

    if (label == NULL) {
        return;
    }

    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_secondary,
                             MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    const float height = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    const mano_rect_t box = mano_cards_loading_box(area, height);

    (void)mano_screen_label(frame, box, label, strlen(label),
                            MANO_THEME_BODY_SIZE, mano_theme_secondary,
                            MANO_TEXT_ALIGN_CENTER);
}

static mano_card_dialog_action_t card_action_of(mano_dialog_action_t action) {
    switch (action) {
    case MANO_DIALOG_ACTION_CONFIRM:
        return MANO_CARD_DIALOG_ACTION_CONFIRM;
    case MANO_DIALOG_ACTION_CANCEL:
        return MANO_CARD_DIALOG_ACTION_CANCEL;
    default:
        return MANO_CARD_DIALOG_ACTION_NONE;
    }
}

mano_card_dialog_action_t mano_cards_draw_delete_modal(mano_frame_t *frame,
                                                       float opacity,
                                                       bool interactive,
                                                       const char *text,
                                                       size_t text_size) {
    const char *title =
        mano_locale_tr(mano_locale_instance(), "dialogDeleteTitle", 17);

    const char *confirm =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    const mano_dialog_prompt_t prompt = {
        .title = title,
        .title_size = title != NULL ? strlen(title) : 0U,
        .text = text,
        .text_size = text_size,
        .confirm = confirm,
        .confirm_size = confirm != NULL ? strlen(confirm) : 0U,
        .danger = true,
        .cancel = true,
    };

    return card_action_of(
        mano_dialog_prompt_draw(frame, opacity, interactive, &prompt));
}

mano_card_dialog_action_t mano_cards_draw_package_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size, const char *confirm,
    size_t confirm_size, bool cancel, bool danger) {
    const mano_dialog_prompt_t prompt = {
        .title = title,
        .title_size = title_size,
        .text = text,
        .text_size = text_size,
        .confirm = confirm,
        .confirm_size = confirm_size,
        .danger = danger,
        .cancel = cancel,
    };

    return card_action_of(
        mano_dialog_prompt_draw(frame, opacity, interactive, &prompt));
}

mano_card_dialog_action_t mano_cards_draw_message_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size) {
    const char *confirm = mano_locale_tr(mano_locale_instance(), "commonOk", 8);

    const mano_dialog_prompt_t prompt = {
        .title = title,
        .title_size = title_size,
        .text = text,
        .text_size = text_size,
        .confirm = confirm,
        .confirm_size = confirm != NULL ? strlen(confirm) : 0U,
        .danger = false,
        .cancel = false,
    };

    return card_action_of(
        mano_dialog_prompt_draw(frame, opacity, interactive, &prompt));
}
