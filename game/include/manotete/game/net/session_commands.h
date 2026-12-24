#ifndef MANOTETE_GAME_NET_SESSION_COMMANDS_H
#define MANOTETE_GAME_NET_SESSION_COMMANDS_H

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
class session_commands {
  public:
    explicit session_commands(session &owner);
    ~session_commands();
    session_commands(const session_commands &) = delete;
    session_commands &operator=(const session_commands &) = delete;
    session_commands(session_commands &&) = delete;
    session_commands &operator=(session_commands &&) = delete;

    void send_chat_message(const message_chat &chat);

    [[nodiscard]] std::uint32_t cooldown_remaining(std::uint64_t now_ms) const;
    [[nodiscard]] bool can_speak() const;
    void send_chat(std::string_view text, data::tts_tone tone);
    void send_move(int scene_data);
    void send_teleport(std::uint32_t target);
    void send_stand(std::uint32_t target);
    void send_expression(std::uint32_t index);
    void send_admin_login(std::string_view password);
    void send_kick(std::uint32_t target);
    [[nodiscard]] bool observer_mode() const;
    void submit_chat(std::string_view text, data::tts_tone tone);
    void submit_preset(std::size_t index);
    void submit_move(int scene_data);
    void submit_stand(std::uint32_t target);
    void submit_expression(std::uint32_t index);
    void submit_teleport(std::uint32_t target);
    [[nodiscard]] bool admin_available() const;
    void submit_admin_login(std::string_view password);
    void submit_kick(std::uint32_t target);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_COMMANDS_H
