#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/network/host_types.h"
#include "manotete/game/net/character_json.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session_context.h"

namespace manotete::game::net {
class session;

/// Internal component of a live session, implemented in one translation unit.
class session_messages {
  public:
    explicit session_messages(session &owner);
    ~session_messages();
    session_messages(const session_messages &) = delete;
    session_messages &operator=(const session_messages &) = delete;
    session_messages(session_messages &&) = delete;
    session_messages &operator=(session_messages &&) = delete;

    void reject_unopened_room(std::uint32_t peer_id);

    void handle_client_message(std::uint32_t type, const void *data,
                               std::size_t size);

    void client_send_on(msg type, const void *data, std::size_t size,
                        std::uint32_t channel);

    void client_send(msg type, const void *data, std::size_t size);
    void pump_upload_request();

    void handle_net_event(bool from_server, engine::network::event_kind kind,
                          std::uint32_t peer, std::uint32_t type,
                          const void *data, std::size_t size);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_H
