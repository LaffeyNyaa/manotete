#include "manotete/game/ui/script_edit_chrome.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/game/ui/script_edit_chrome_dropdown.h"

const char *mano_script_tr(const char *key) {
    if (key == NULL) {
        return "";
    }

    const char *text = mano_locale_tr(mano_locale_instance(), key, strlen(key));
    return text != NULL ? text : key;
}

mano_text_result_t mano_script_format_va(const char *key, va_list args) {
    if (key == NULL) {
        mano_text_result_t empty = {MANO_ERR_INVALID, NULL};
        return empty;
    }

    return mano_locale_format_va(mano_locale_instance(), key, args);
}

mano_text_result_t mano_script_format(const char *key, ...) {
    va_list args;
    va_start(args, key);
    const mano_text_result_t result = mano_script_format_va(key, args);
    va_end(args);
    return result;
}

void mano_script_edit_chrome_close_scrolled_dropdown(
    const mano_script_dropdown_clip_t *clip, bool *open) {
    if (*open &&
        mano_rect_empty(mano_rect_intersect(clip->view, clip->value_box))) {
        *open = false;
    }
}

bool mano_script_edit_chrome_button(const mano_frame_t *frame,
                                    mano_widget_id_t id, mano_rect_t box,
                                    const char *label, size_t label_size,
                                    float alpha,
                                    mano_script_chrome_look_t look) {
    mano_button_style_t style;
    style.primary = look.primary;
    style.danger = look.danger;
    style.disabled = !look.enabled;
    style.font_size = look.size;
    style.align = MANO_TEXT_ALIGN_CENTER;
    style.alpha = alpha;
    style.face_alpha = 1.0F;

    return mano_button_widget_button(mano_frame_buttons(frame), id, box, label,
                                     label_size, &style);
}

void mano_script_edit_chrome_dropdown(
    const mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_text_list_t *options, int selected, const bool *open,
    float alpha, mano_script_pick_fn on_pick, const void *user, bool enabled,
    bool centered, mano_script_dropdown_insets_t insets,
    const mano_rect_t *panel_area) {
    const size_t count = options != NULL ? options->count : 0;

    if (selected < 0 || (size_t)selected >= count) {
        selected = 0;
    }

    const char *shown = count > 0 ? options->items[(size_t)selected] : "";

    mano_script_chrome_dropdown_draw(frame, id, box, options, shown, count,
                                     selected, open, alpha, on_pick, user,
                                     enabled, centered, insets, panel_area);
}

float mano_script_edit_chrome_section_title(const mano_frame_t *frame,
                                            mano_rect_t box, const char *title,
                                            size_t title_size, float alpha) {
    const mano_text_style_t style = mano_make_text_style(
        20, mano_color_scaled_alpha(mano_theme_body_text, alpha),
        MANO_TEXT_ALIGN_LEFT, box.h, MANO_FONT_FACE_TITLE);

    const mano_rect_t text_box = {
        box.x + 13.0F,
        box.y,
        box.w - 13.0F,
        box.h,
    };

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), text_box, title,
                                   title_size, &style);

    return box.h;
}
