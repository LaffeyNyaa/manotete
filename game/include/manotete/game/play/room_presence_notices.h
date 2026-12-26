#ifndef MANOTETE_GAME_PLAY_ROOM_PRESENCE_NOTICES_H
#define MANOTETE_GAME_PLAY_ROOM_PRESENCE_NOTICES_H

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"

namespace manotete::game::play::detail {
/// The presence notices a state comparison produces: which member connected,
/// arrived in the local scene, or left it for another one, and the name each
/// notice uses.
struct room_presence_notices {
    /// The name a notice uses: a character when the member plays one, the
    /// player itself before it picked one, so no notice ever appears without a
    /// name.
    /// @param info Read-only net::message_player borrowed for the call.
    /// @param character True to enable character; false to leave it off.
    /// @return UTF-8 text produced by the call.
    /// @throws std::bad_alloc when allocating state or buffers.
    static std::string notice_name(const net::message_player &info,
                                   bool character);

    /// Compares one member against the previous state and pushes the notice it
    /// earned, if any.
    /// @param target Destination selected by the current layout or request.
    /// @param speaker Localized speaker name, empty when no caption is shown.
    /// @param members Borrowed non-owning view of the caller's elements.
    /// @param local_scene Borrowed std::optional<std::int32_t> supplied by the
    /// caller.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void update_member_notice(room &target, const player &speaker,
                                     std::span<const player> members,
                                     std::optional<std::int32_t> local_scene);
};
} // namespace manotete::game::play::detail

#endif // MANOTETE_GAME_PLAY_ROOM_PRESENCE_NOTICES_H
