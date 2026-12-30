#include "manotete/game/ui/cards.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/card_dialog_drawer.h"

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

mano_card_dialog_action_t mano_cards_draw_delete_modal(mano_frame_t *frame,
                                                       float opacity,
                                                       bool interactive,
                                                       const char *text,
                                                       size_t text_size) {
    const char *title =
        mano_locale_tr(mano_locale_instance(), "dialogDeleteTitle", 17);

    const char *confirm =
        mano_locale_tr(mano_locale_instance(), "commonDelete", 12);

    const mano_card_dialog_copy_t copy = {
        title,   title != NULL ? strlen(title) : 0,     text, text_size,
        confirm, confirm != NULL ? strlen(confirm) : 0, true,
    };

    return mano_card_dialog_drawer_draw_dialog(frame, opacity, interactive,
                                               &copy, true);
}

mano_card_dialog_action_t mano_cards_draw_package_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size, const char *confirm,
    size_t confirm_size, bool cancel, bool danger) {
    const mano_card_dialog_copy_t copy = {
        title, title_size, text, text_size, confirm, confirm_size, danger,
    };

    return mano_card_dialog_drawer_draw_dialog(frame, opacity, interactive,
                                               &copy, cancel);
}

mano_card_dialog_action_t mano_cards_draw_message_modal(
    mano_frame_t *frame, float opacity, bool interactive, const char *title,
    size_t title_size, const char *text, size_t text_size) {
    const char *confirm = mano_locale_tr(mano_locale_instance(), "commonOk", 8);

    const mano_card_dialog_copy_t copy = {
        title,     title_size, text,
        text_size, confirm,    confirm != NULL ? strlen(confirm) : 0,
        false,
    };

    return mano_card_dialog_drawer_draw_dialog(frame, opacity, interactive,
                                               &copy, false);
}
