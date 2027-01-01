#include "manotete/game/ui/script_edit_chrome_dropdown.h"

#include <stddef.h>
#include <string.h>

#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/dropdown_helpers.h"
#include "manotete/game/ui/form.h"

void mano_script_chrome_dropdown_draw(
    const mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_text_list_t *options, const char *shown, size_t count,
    int selected, bool *open, float alpha, mano_script_pick_fn on_pick,
    const void *user, bool enabled, bool centered,
    mano_script_dropdown_insets_t insets, mano_rect_t *panel_area) {
    const char *const *items = options != NULL && options->items != NULL
                                   ? (const char *const *)options->items
                                   : NULL;

    if (items == NULL) {
        count = 0U;
    } else if (count > options->count) {
        count = options->count;
    }

    const bool usable = enabled && count > 0U;

    if (!usable) {
        *open = false;
    }

    const size_t shown_size = shown != NULL ? strlen(shown) : 0U;
    const bool has_current = selected >= 0 && (size_t)selected < count;
    const size_t current = has_current ? (size_t)selected : 0U;

    (void)mano_dropdown_widget_button(mano_frame_dropdowns(frame), id, box,
                                      shown, shown_size, open, usable, alpha);

    if (usable) {
        mano_dropdown_state_t state = {
            .open = *open,
            .has_selected = has_current,
            .selected = current,
        };

        const int picked = mano_dropdown_animate(frame, id, box, items, count,
                                                 &state, NULL, NULL, alpha);

        *open = state.open;

        if (picked >= 0 && on_pick != NULL) {
            on_pick(picked, user);
        }
    } else {
        // A disabled or empty dropdown still lets an open panel fade away.
        (void)mano_form_dropdown_reveal(frame, id, false);
    }

    const float reveal = mano_frame_state(frame, id)->reveal;

    if (panel_area != NULL && count > 0U && (*open || reveal > 0.0F)) {
        *panel_area = mano_dropdown_widget_panel_box(
            mano_frame_dropdowns(frame), box, count, reveal);
    }

    if (!*open && reveal <= 0.0F) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame), id);
    }

    (void)centered;
    (void)insets;
}
