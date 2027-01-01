#include "manotete/game/ui/bots_conversation.h"
#include "manotete/game/ui/play_shared.h"

void mano_play_draw_conversation_empty(const mano_frame_t *frame,
                                       mano_rect_t pane, float opacity) {
    mano_bots_conversation_draw_empty(frame, pane, opacity);
}

void mano_play_draw_conversation(const mano_frame_t *frame,
                                 const mano_bot_info_t *bot,
                                 const mano_bot_window_view_t *view,
                                 mano_rect_t pane, bool ready, float opacity,
                                 const mano_play_room_driver_t *driver) {
    mano_bots_conversation_draw(frame, bot, view, pane, ready, opacity, driver);
}
