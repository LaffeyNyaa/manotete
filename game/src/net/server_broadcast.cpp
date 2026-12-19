#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net::server_detail {
void handle_broadcast(server_state &state, server_peer &peer,
                      const message_broadcast &broadcast) {
    if (!peer.ingame || !peer.admin) {
        return;
    }

    const std::string text{wire_text(broadcast.text)};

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
    wire_copy(message.text, text);
    state.broadcast(msg::Broadcast, &message, sizeof(message), true);

    // A broadcast is a room-wide utterance: it ignores every scene's existing
    // cooldown, yet opens the same one everywhere, so each scene can reject
    // the utterance that would immediately follow it.
    const std::uint64_t now = SDL_GetTicks();

    std::ranges::fill(state.cooldown_until, now + server_chat_cooldown_ms);

    if (const data::map *map_data = server_map(state); map_data != nullptr) {
        const std::size_t scene_count =
            std::min<std::size_t>(map_data->scenes.size(), max_scenes);

        // One packet for every scene's fresh cooldown: a per-scene stream made
        // an admin broadcast a burst of messages on the reliable channel.
        std::vector<message_cooldown> cooldowns;

        cooldowns.reserve(scene_count);

        for (std::size_t scene = 0; scene < scene_count; ++scene) {
            message_cooldown cooldown{};
            cooldown.scene = static_cast<std::int32_t>(scene);
            cooldown.remaining_ms = server_chat_cooldown_ms;
            cooldowns.push_back(cooldown);
        }

        std::vector<std::uint8_t> packet;
        encode_cooldown_batch(cooldowns, packet);
        state.broadcast(msg::Cooldown, packet.data(), packet.size(), true);
    }

    bot_hear_broadcast(state, text);

    engine::core::log_info(engine::i18n::key::logBroadcastSent, text.c_str());
}
} // namespace manotete::game::net::server_detail
