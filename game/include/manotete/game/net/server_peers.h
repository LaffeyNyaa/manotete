#ifndef MANOTETE_GAME_NET_SERVER_PEERS_H
#define MANOTETE_GAME_NET_SERVER_PEERS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
/// The peers, admission wait and ping bookkeeping of a serving room.
class server_peers {
  public:
    server_peers();
    ~server_peers();
    server_peers(const server_peers &) = delete;
    server_peers &operator=(const server_peers &) = delete;
    server_peers(server_peers &&) = delete;
    server_peers &operator=(server_peers &&) = delete;

    std::vector<server_peer> &peers();
    [[nodiscard]] const std::vector<server_peer> &peers() const;

    /// The last time the log reported why a peer is still held outside.
    std::uint64_t &accept_log_ticks();

    [[nodiscard]] const std::uint64_t &accept_log_ticks() const;

    std::uint64_t &ping_ticks();
    [[nodiscard]] const std::uint64_t &ping_ticks() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_PEERS_H
