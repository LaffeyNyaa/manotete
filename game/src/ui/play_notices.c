#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_notice_stack.h"
#include "manotete/game/ui/play_notices_view.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_view.h"

#define MANO_PLAY_NOTICE_HEIGHT_SHARE 0.30F
#define MANO_PLAY_NOTICE_TOP_MARGIN 12.0F

void mano_play_view_draw_play_notices(mano_play_view_t *view,
                                      const mano_game_t *game,
                                      const mano_frame_t *frame) {
    if (view == NULL || mano_game_active_play_room_const(game) == NULL) {
        return;
    }

    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_notices_view_state_t *notices_view = &state->notices_view;

    mano_play_notices_view_refresh(notices_view, game);

    for (size_t index = 0; index < notices_view->notices.count; ++index) {
        mano_play_notice_stack_advance(
            &notices_view->notices.items[index],
            mano_frame_metrics_dt(mano_frame_metrics_of(frame)));
    }

    mano_play_notice_stack_limit(&notices_view->notices);
    mano_play_notice_stack_prune(&notices_view->notices);

    mano_play_notice_measure_list_t measures =
        mano_play_notice_stack_measure(frame, &notices_view->notices);

    // Both limits hand their lines to fade out from the top: how many the
    // screen keeps, and how much of it their text may take.
    mano_play_notice_stack_trim(
        &notices_view->notices, &measures,
        (float)mano_frame_metrics_dp_height(mano_frame_metrics_of(frame)) *
            MANO_PLAY_NOTICE_HEIGHT_SHARE);

    float next_y = MANO_PLAY_NOTICE_TOP_MARGIN;

    for (size_t index = 0;
         index < notices_view->notices.count && index < measures.count;
         ++index) {
        mano_play_notice_stack_layout(frame,
                                      &notices_view->notices.items[index],
                                      &measures.items[index], &next_y);
    }

    free(measures.items);
}
