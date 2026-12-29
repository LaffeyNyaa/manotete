#include "manotete/game/ui/panel_block.h"

#include <stdlib.h>

#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/game/ui/input_block.h"

struct mano_panel_block {
    mano_frame_t *frame;
    mano_input_block_t *block;
};

mano_panel_block_t *mano_panel_block_create(mano_frame_t *frame) {
    mano_panel_block_t *scope = calloc(1, sizeof(*scope));

    if (scope == NULL) {
        return NULL;
    }

    scope->frame = frame;
    return scope;
}

void mano_panel_block_destroy(mano_panel_block_t *scope) {
    if (scope == NULL) {
        return;
    }

    mano_input_block_destroy(scope->block);
    free(scope);
}

void mano_panel_block_cover(mano_panel_block_t *scope, bool open,
                            mano_rect_t value_box, size_t option_count) {
    if (scope == NULL || scope->block != NULL || !open ||
        !mano_focus_state_interactive(mano_frame_focus(scope->frame))) {
        return;
    }

    const mano_rect_t panel = mano_dropdown_widget_panel_box(
        mano_frame_dropdowns(scope->frame), value_box, option_count, 1.0F);

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(scope->frame));

    if (mano_rect_contains_point(panel, mouse)) {
        scope->block = mano_input_block_create(scope->frame);
    }
}
