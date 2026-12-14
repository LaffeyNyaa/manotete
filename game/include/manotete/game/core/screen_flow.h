#ifndef MANOTETE_GAME_CORE_SCREEN_FLOW_H
#define MANOTETE_GAME_CORE_SCREEN_FLOW_H

namespace manotete::game::core {
struct state;

/** Advances the screen fade and runs the side effects of the screen that the
    fade just revealed. */
void update_transition(state &game);

/** Drops the texture cache only while the frame is hidden, because a texture
    destroyed under a screen that still draws it reads as a flash. */
void release_pending_assets(state &game);

/** Stops the track this game started, leaving a preview that took the output
    over alone. */
void stop_music(state &game);
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_SCREEN_FLOW_H
