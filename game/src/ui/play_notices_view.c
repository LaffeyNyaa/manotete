#include "manotete/game/ui/play_notices_view.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/ui/play_shared.h"

void mano_play_notices_view_refresh(mano_play_notices_view_state_t *view,
                                    mano_game_t *game) {
    if (view == NULL) {
        return;
    }

    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    for (size_t index = 0; index < room->notices.count; ++index) {
        const mano_play_notice_t *event = &room->notices.items[index];

        if (event->generation <= view->cursor) {
            continue;
        }

        view->cursor = event->generation;

        if (view->notices.count == view->notices.capacity) {
            const size_t capacity =
                view->notices.capacity == 0U ? 8U : view->notices.capacity * 2U;

            mano_play_ui_notice_t *items =
                realloc(view->notices.items, capacity * sizeof(*items));

            if (items == NULL) {
                return;
            }

            view->notices.items = items;
            view->notices.capacity = capacity;
        }

        mano_play_ui_notice_t *notice =
            &view->notices.items[view->notices.count++];

        memset(notice, 0, sizeof(*notice));
        notice->phase = MANO_PLAY_UI_NOTICE_FADE_IN;

        const char *text = event->text != NULL ? event->text : "";
        const size_t size = strlen(text);
        char *copy = malloc(size + 1U);

        if (copy != NULL) {
            memcpy(copy, text, size + 1U);
            notice->text = copy;
        }
    }
}
