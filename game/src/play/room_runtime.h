#ifndef MANOTETE_GAME_PLAY_ROOM_RUNTIME_H
#define MANOTETE_GAME_PLAY_ROOM_RUNTIME_H

#include <vector>

#include "manotete/game/play/room.h"

namespace manotete::game::play::detail {
/// Carries the state of an already-known member over to its updated entry, so a
/// room snapshot never resets an animation or restarts a cross-fade it did not
/// actually change.
struct room_runtime {
    /// Carries the animation and character state of an already-known member
    /// over to its updated entry, and starts an expression cross-fade when the
    /// room switched the expression of a member whose sprite can show it.
    /// @param target Destination selected by the current layout or request.
    /// @param old_players Read-only std::vector<player> borrowed for the call.
    static void copy_runtime(player &target,
                             const std::vector<player> &old_players);
};
} // namespace manotete::game::play::detail

#endif // MANOTETE_GAME_PLAY_ROOM_RUNTIME_H
