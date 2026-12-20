#ifndef MANOTETE_GAME_NET_LOCAL_OFFER_H
#define MANOTETE_GAME_NET_LOCAL_OFFER_H

#include <array>
#include <cstdint>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol.h"

namespace manotete::game::net {
struct server_state;
struct session;

/// Catalogues one file from this machine's data directory under the room's own
/// ownership, so a room that serves what it has can offer it; `owned` also
/// records it for this client's own offer manifest. The file's digest is
/// hashed on a worker and registered on the next room update, so false only
/// means the file is missing or out of range now or the worker refused it.
bool publish_local_file(session &session_data, server_state &state,
                        resource_kind kind, std::string_view rel, bool owned);

/// Catalogues a file whose size and digest a worker already computed, exactly
/// like publish_local_file but without touching the disk on the calling
/// thread.
bool register_local_offer(session &session_data, server_state &state,
                          resource_kind kind, std::string_view rel,
                          std::string_view path, std::uint32_t size,
                          engine::core::const_byte_span digest, bool owned);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_LOCAL_OFFER_H
