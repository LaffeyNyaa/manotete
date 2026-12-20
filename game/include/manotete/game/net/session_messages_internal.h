#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/game/net/protocol_core.h"

/// Message handling shared by the client session's message sources. The payload
/// was already checked against the message's minimum size by the dispatcher.
namespace manotete::game::net {
struct session;

/// Sends one message to the host on `channel`, so the control traffic and a
/// chunk stream share one null check and one call instead of one copy each.
void client_send_on(session &session_data, msg type, const void *data,
                    std::size_t size, std::uint32_t channel);

/// Queues one local file for background hashing and offering; the kind travels
/// as the wire ordinal it will be sent under.
void queue_offer(session &session_data, std::string_view rel,
                 resource_kind kind, std::uint32_t owner);

/// Queues a local file whose absolute path the caller already resolved, used
/// by room script snapshots that live outside the library tree.
void queue_offer_path(session &session_data, std::string_view rel,
                      std::string_view path, resource_kind kind,
                      std::uint32_t owner);

/// Applies one room, catalog, role or bot message the client received.
void handle_room_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size);

/// Applies one chat, broadcast, voice or voice-status message.
void handle_chat_message(session &session_data, std::uint32_t type,
                         const void *data, std::size_t size);

/// The text of an inbound utterance as the room may hold it, and one `WARN`
/// when it had to be repaired: a leaked reasoning trace or a crafted clip then
/// leaves a line in the log instead of only showing as odd text on screen.
/// `speaker` is the utterance's sender, or zero for a broadcast, which has no
/// one to name.
std::string repair_inbound_text(const session &session_data,
                                std::uint32_t speaker, std::string_view text);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_INTERNAL_H
