#include "manotete/game/ui/play_history_view.h"

#include "manotete/game/ui/play_history_measure.h"
#include "manotete/game/ui/play_shared.h"

void mano_play_history_view_hide(mano_play_history_view_state_t *view) {
    if (view != NULL) {
        view->open = false;
    }
}

void mano_play_history_view_release(mano_play_history_view_state_t *view) {
    if (view == NULL) {
        return;
    }

    mano_play_history_layout_release(&view->layout);
    view->voice_utterance = 0;
    mano_play_fade_reset(&view->fade);
    view->open = false;
}
