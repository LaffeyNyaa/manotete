#ifndef MANOTETE_GAME_NET_LOCAL_OFFER_H
#define MANOTETE_GAME_NET_LOCAL_OFFER_H

#include <array>
#include <cstdint>
#include <string>

#include "manotete/game/net/protocol.h"

namespace manotete::game::net {
struct server_state;
struct session;

/** Catalogues one file from this machine's data directory under the room's own
    ownership, so a room that serves what it has can offer it; `owned` also
    records it for this client's own offer manifest. */
bool publish_local_file(session &session_data, server_state &state,
                        resource_kind kind, const std::string &rel, bool owned);

/** Catalogues a file whose size and digest a worker already computed, exactly
    like publish_local_file but without touching the disk on the calling
    thread. */
bool register_local_offer(session &session_data, server_state &state,
                          resource_kind kind, const std::string &rel,
                          const std::string &path, std::uint32_t size,
                          const std::array<std::uint8_t, hash_size> &digest,
                          bool owned);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_LOCAL_OFFER_H
