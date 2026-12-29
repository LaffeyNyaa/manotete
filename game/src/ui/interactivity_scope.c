#include "manotete/game/ui/interactivity_scope.h"

#include "manotete/engine/ui/focus_state.h"

mano_interactivity_scope_t mano_interactivity_scope_begin(mano_frame_t *frame,
                                                          bool value) {
    mano_interactivity_scope_t scope;
    scope.frame = frame;
    scope.restore = mano_focus_state_interactive(mano_frame_focus(frame));
    mano_focus_state_set_interactive(mano_frame_focus(frame), value);
    return scope;
}

void mano_interactivity_scope_end(mano_interactivity_scope_t *scope) {
    if (scope != NULL && scope->frame != NULL) {
        mano_focus_state_set_interactive(mano_frame_focus(scope->frame),
                                         scope->restore);
    }
}
