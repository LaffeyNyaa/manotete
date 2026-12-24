#ifndef MANOTETE_GAME_NET_SESSION_NET_H
#define MANOTETE_GAME_NET_SESSION_NET_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Internal component of a live session, implemented in one translation unit.
class session_net {
  public:
    explicit session_net(session &owner);
    ~session_net();
    session_net(const session_net &) = delete;
    session_net &operator=(const session_net &) = delete;
    session_net(session_net &&) = delete;
    session_net &operator=(session_net &&) = delete;

    void try_send_claim();

    [[nodiscard]] bool request_role(const playable_role &role);
    [[nodiscard]] bool request_observer();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_NET_H
