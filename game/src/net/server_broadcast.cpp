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
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
void server_state::handle_broadcast(server_peer &peer,
                                    const message_broadcast &payload) {
    if (!peer.ingame || !peer.admin) {
        return;
    }

    const std::string text{wire_text(payload.text)};

    if (text.empty()) {
        return;
    }

    const moderation_result review = moderation::review_chat(text);

    if (review.blocked) {
        message_chat_rejected rejected{};
        rejected.reason = static_cast<std::uint32_t>(review.category);

        send(peer.id, msg::ChatRejected, &rejected, sizeof(rejected));

        engine::core::log_warning(engine::i18n::key::logBroadcastBlocked);

        return;
    }

    message_broadcast message{};
    wire_writer{message.text}.copy(text);
    broadcast(msg::Broadcast, &message, sizeof(message), true);

    // A broadcast is a room-wide utterance: it ignores every scene's existing
    // cooldown, yet opens the same one everywhere, so each scene can reject
    // the utterance that would immediately follow it.
    const std::uint64_t now = SDL_GetTicks();

    std::ranges::fill(cooldown_until(), now + server_chat_cooldown_ms);

    if (const data::map *map_data = server_map(); map_data != nullptr) {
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
        protocol_wire::encode_cooldown_batch(cooldowns, packet);
        broadcast(msg::Cooldown, packet.data(), packet.size(), true);
    }

    bot_hear_broadcast(text);

    engine::core::log_info(engine::i18n::key::logBroadcastSent, text.c_str());
}
} // namespace manotete::game::net
