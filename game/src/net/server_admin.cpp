#include <cstdint>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace server_detail {

void handle_admin_login(server_state &state, server_peer &peer,
                        const message_admin_login &login) {
    const std::string_view configured = state.owner->admin_password;

    /** An empty configured password keeps the room shut instead of letting an
        empty wire field pass as a match. */
    const bool accepted =
        !configured.empty() &&
        wire_text(login.password, sizeof(login.password)) == configured;

    message_admin_result result{};
    result.ok = accepted ? 1 : 0;

    peer.admin = accepted;
    state.send(peer.id, msg::AdminResult, &result, sizeof(result));
}

void handle_kick(server_state &state, server_peer &peer,
                 const message_kick &kick) {
    if (!peer.admin || kick.target == 0 || kick.target == peer.id) {
        return;
    }

    /** A bot has no peer to message or disconnect, so it leaves the room at
        once and the bot removal path announces it to the admin windows. */
    if (bot_find(state, kick.target) != nullptr) {
        bot_remove(state, kick.target);
        return;
    }

    server_peer *target = peer_find(state, kick.target);

    if (target == nullptr) {
        return;
    }

    message_kicked kicked{};
    state.send(target->id, msg::Kicked, &kicked, sizeof(kicked));
    target->disconnect_at = SDL_GetTicks() + server_kick_delay_ms;

    engine::core::log_info(engine::i18n::key::logPlayerKicked,
                           static_cast<unsigned long long>(target->id));
}

} // namespace server_detail
} // namespace manotete::game::net
