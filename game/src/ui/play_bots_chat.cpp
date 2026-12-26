#include "manotete/game/ui/bots_conversation.h"
#include "manotete/game/ui/play_shared.h"

namespace manotete::game::ui {
void play_shared_helpers::draw_conversation_empty(frame &frame,
                                                  const rect &pane,
                                                  float opacity) {
    detail::bots_conversation::draw_empty(frame, pane, opacity);
}

void play_shared_helpers::draw_conversation(
    frame &frame, const net::bot_info &bot, bot_window_view &view,
    const rect &pane, bool ready, float opacity, play::room_driver *driver) {
    detail::bots_conversation::draw(frame, bot, view, pane, ready, opacity,
                                    driver);
}
} // namespace manotete::game::ui
