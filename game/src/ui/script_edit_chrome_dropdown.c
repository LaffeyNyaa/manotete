#include "manotete/game/ui/script_edit_chrome_dropdown.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/widget_common.h"

void mano_script_chrome_dropdown_impl(
    mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_text_list_t *options, const char *shown, size_t count,
    int selected, bool *open, float alpha, mano_script_pick_fn on_pick,
    void *user, bool enabled, bool centered,
    mano_script_dropdown_insets_t insets, mano_rect_t *panel_area) {
    const bool usable = enabled && count > 0;

    if (!usable) {
        *open = false;
    }

    const size_t shown_size = shown != NULL ? strlen(shown) : 0;
    const bool has_current = selected >= 0 && (size_t)selected < count;
    const size_t current = has_current ? (size_t)selected : 0;

    (void)mano_dropdown_widget_button(mano_frame_dropdowns(frame), id, box,
                                      shown, shown_size, open, usable, alpha);

    mano_dropdown_option_t *entries = NULL;

    if (count > 0) {
        entries = malloc(count * sizeof(*entries));
    }

    if (entries != NULL) {
        for (size_t i = 0; i < count; ++i) {
            entries[i].text = options->items[i];
            entries[i].size = strlen(options->items[i]);
        }
    }

    const mano_widget_state_t *state = mano_frame_state(frame, id);
    const float reveal = state != NULL ? state->reveal : 0.0F;
    const size_t actual_count = entries != NULL ? count : 0;

    mano_dropdown_widget_panel(mano_frame_dropdowns(frame), id, box, entries,
                               actual_count, reveal, alpha, has_current,
                               current, false);

    const int picked = mano_dropdown_widget_panel_pick(
        mano_frame_dropdowns(frame), id, box, actual_count);

    if (picked >= 0 && on_pick != NULL) {
        on_pick(picked, user);
    }

    free(entries);

    if (panel_area != NULL && (*open || reveal > 0.0F)) {
        *panel_area = mano_dropdown_widget_panel_box(
            mano_frame_dropdowns(frame), box, count, reveal);
    }

    if (!*open && reveal <= 0.0F) {
        mano_scroll_widget_reset(mano_frame_scrolling(frame), id);
    }

    (void)centered;
    (void)insets;
}
