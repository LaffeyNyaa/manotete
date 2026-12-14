#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/net/protocol_core.h"

/** Message handling shared by the client session's message sources. The payload
    was already checked against the message's minimum size by the dispatcher. */
namespace manotete::game::net {
struct session;

/** Sends one message to the host on `channel`, so the control traffic and a
    chunk stream share one null check and one call instead of one copy each. */
void client_send_on(session &session_data, msg type, const void *data,
                    std::size_t size, std::uint32_t channel);

/** Queues one local file for background hashing and offering; the kind travels
    as the wire ordinal it will be sent under. */
void queue_offer(session &session_data, const std::string &rel,
                 resource_kind kind, std::uint32_t owner);

/** Applies one room, catalog, role or bot message the client received. */
void handle_room_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size);

/** Applies one chat, broadcast, voice or voice-status message. */
void handle_chat_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H
