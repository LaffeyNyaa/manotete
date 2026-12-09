#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace server_detail {

void handle_broadcast(server_state &state, server_peer &peer,
                      const message_broadcast &broadcast) {
    if (!peer.ingame || !peer.admin) {
        return;
    }

    const std::string text{wire_text(broadcast.text, chat_capacity)};

    if (text.empty()) {
        return;
    }

    const moderation_result review = review_chat(text);

    if (review.blocked) {
        message_chat_rejected rejected{};
        rejected.reason = static_cast<std::uint32_t>(review.category);

        state.send(peer.id, msg::ChatRejected, &rejected, sizeof(rejected));

        engine::core::log_warning(engine::i18n::key::logBroadcastBlocked);

        return;
    }

    message_broadcast message{};
    wire_copy(message.text, sizeof(message.text), text);
    state.broadcast(msg::Broadcast, &message, sizeof(message), true);

    /** A broadcast is a room-wide utterance: it ignores every scene's existing
        cooldown, yet opens the same one everywhere, so each scene can reject
        the utterance that would immediately follow it. */
    const std::uint64_t now = SDL_GetTicks();

    for (std::size_t slot = 0; slot < max_scenes; ++slot) {
        state.cooldown_until[slot] = now + server_chat_cooldown_ms;
    }

    if (const data::map *map_data = server_map(state); map_data != nullptr) {
        const std::size_t scene_count =
            std::min<std::size_t>(map_data->scenes.size(), max_scenes);

        for (std::size_t scene = 0; scene < scene_count; ++scene) {
            message_cooldown cooldown{};
            cooldown.scene = static_cast<std::int32_t>(scene);
            cooldown.remaining_ms = server_chat_cooldown_ms;
            state.broadcast(msg::Cooldown, &cooldown, sizeof(cooldown), true);
        }
    }

    bot_hear_broadcast(state, text);

    engine::core::log_info(engine::i18n::key::logBroadcastSent, text.c_str());
}

} // namespace server_detail
} // namespace manotete::game::net
