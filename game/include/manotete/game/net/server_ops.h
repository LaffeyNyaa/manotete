#ifndef MANOTETE_GAME_NET_SERVER_OPS_H
#define MANOTETE_GAME_NET_SERVER_OPS_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session.h"

namespace manotete::game::net {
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
