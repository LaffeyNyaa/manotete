#ifndef MANOTETE_GAME_NET_SERVER_ROLES_H
#define MANOTETE_GAME_NET_SERVER_ROLES_H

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
/// The roles, history and scene cooldowns of a serving room.
class server_roles {
  public:
    server_roles();
    ~server_roles();
    server_roles(const server_roles &) = delete;
    server_roles &operator=(const server_roles &) = delete;
    server_roles(server_roles &&) = delete;
    server_roles &operator=(server_roles &&) = delete;

    std::array<std::uint64_t, max_scenes> &cooldown_until();

    [[nodiscard]] const std::array<std::uint64_t, max_scenes> &
    cooldown_until() const;

    std::vector<server_role> &roles();
    [[nodiscard]] const std::vector<server_role> &roles() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_ROLES_H
