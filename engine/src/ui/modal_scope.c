#include "manotete/engine/ui/modal_scope.h"

#include <stdlib.h>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/surface_painter.h"

struct mano_modal_scope {
    mano_frame_t *target;
    bool blocking;
    bool saved;
};

mano_modal_scope_t *mano_modal_scope_create(mano_frame_t *target, float opacity,
                                            bool block_input) {
    mano_modal_scope_t *scope = malloc(sizeof(mano_modal_scope_t));

    if (scope == NULL) {
        return NULL;
    }

    scope->target = target;
    scope->blocking = block_input;

    scope->saved = block_input
                       ? mano_focus_state_interactive(mano_frame_focus(target))
                       : true;

    mano_surface_painter_modal_backdrop(mano_frame_surfaces(target), opacity);

    if (block_input) {
        mano_focus_state_set_interactive(mano_frame_focus(target), false);
    }

    return scope;
}

void mano_modal_scope_destroy(mano_modal_scope_t *scope) {
    if (scope == NULL) {
        return;
    }

    if (scope->blocking) {
        mano_focus_state_set_interactive(mano_frame_focus(scope->target),
                                         scope->saved);
    }

    free(scope);
}
