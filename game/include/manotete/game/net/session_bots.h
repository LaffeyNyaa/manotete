#ifndef MANOTETE_GAME_NET_SESSION_BOTS_H
#define MANOTETE_GAME_NET_SESSION_BOTS_H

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
class session_bots {
  public:
    explicit session_bots(session &owner);
    ~session_bots();
    session_bots(const session_bots &) = delete;
    session_bots &operator=(const session_bots &) = delete;
    session_bots(session_bots &&) = delete;
    session_bots &operator=(session_bots &&) = delete;

    void offer_bot_character();
    void send_bot_add(const message_claim &claim);
    void send_bot_list_request();
    void send_bot_history_request(const play::bot_history_ref &request);
    void handle_bot_list(const message_bot_list &list);
    void handle_bot_state(const message_bot_state &bot);
    void handle_bot_entry(const message_bot_entry &entry);
    void handle_bot_result(const message_bot_result &result);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_BOTS_H
