#ifndef MANOTETE_GAME_NET_SERVER_OPS_H
#define MANOTETE_GAME_NET_SERVER_OPS_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
/// The wire message for one catalog row: its table entry and the resource it
/// names, whose absence or unreadiness simply reports as unavailable.
message_catalog_entry catalog_message(const server_catalog_entry &entry,
                                      const server_resource *resource);

/// The name a presence is listed under: the character it plays, or its own
/// nickname before it picked one.
std::string presence_name(const message_player &info);

/// @param enabled Whether the room turned the online feature on.
/// @param online Whether the configured provider is reachable.
/// @return `1` when both hold, otherwise `0`.
std::uint8_t online_flag(bool enabled, bool online);

/// Whether a snapshot archive rel is one flat ZIP directly under
/// `room-scripts/snapshots/`; the only place a script upload may live.
bool script_snapshot_rel_valid(std::string_view rel);

/// Whether the room may take one more member. Every path into the room,
/// including a computer player's, consults this one rule.
join_admission admit_member(bool already_joined, std::uint32_t members,
                            std::uint32_t capacity);

/// Everyone the room counts against its capacity: peers that entered plus the
/// computer players, which hold a slot each like a peer does.
std::uint32_t member_slots(const std::vector<server_peer> &peers,
                           const std::vector<server_bot> &bots);

/// Whether reserving one more whole file of `bytes` still fits the room's
/// buffer budget; the subtraction keeps a `used` near the type's maximum from
/// wrapping the sum into a false positive.
bool upload_budget_fits(std::size_t used, std::size_t bytes);

/// Whether `sent` already records `hash` inside the need grace window, so the
/// client's repeat request does not start the same file a second time.
bool transfer_recent_match(const server_sent_transfer &sent,
                           engine::core::const_byte_span hash,
                           std::uint64_t now);

/// Builds the server state a hosting session owns.
class server_ops {
  public:
    /// @param session Hosting session the server state belongs to.
    /// @param digests Boot-time resource digests the catalog starts from.
    /// @return The owned server state.
    /// @throws std::bad_alloc when allocating the server state fails.
    static std::unique_ptr<server_state> create(session &session,
                                                const boot_digests &digests);
};

/// A peer pending its disconnect grace still counts as a room member.
bool holds_slot(const server_peer &peer);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_OPS_H
