#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_ROOM_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_ROOM_H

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
class session_messages_room {
  public:
    explicit session_messages_room(session &owner);
    ~session_messages_room();
    session_messages_room(const session_messages_room &) = delete;
    session_messages_room &operator=(const session_messages_room &) = delete;
    session_messages_room(session_messages_room &&) = delete;
    session_messages_room &operator=(session_messages_room &&) = delete;

    [[nodiscard]] std::string script_asset_path(std::string_view rel) const;

    [[nodiscard]] play::script_line
    staged_script_line(const message_script_line &message) const;

    void apply_roles(const message_roles &payload);
    void apply_welcome(const message_welcome &welcome);
    void apply_reject(const message_reject &reject);
    void apply_room_closed(const message_room_closed &closed);
    void apply_room_state_message(const message_room_state &room);
    void apply_room_state_packet(const void *data, std::size_t size);
    void apply_roles_message(const message_roles &roles);
    void apply_role_denied([[maybe_unused]] const message_role_denied &denied);

    void apply_role_history(const message_history &header,
                            const std::uint8_t *body, std::size_t body_size);

    void apply_enter_accepted(const message_enter_accepted &accepted);
    void apply_wait_status(const message_wait_status &status);
    void apply_admin_result(const message_admin_result &result);

    void apply_kicked([[maybe_unused]] const void *data,
                      [[maybe_unused]] std::size_t size);

    void apply_ping(const message_ping &ping);
    void apply_script_state_message(const message_script_state &status);
    void apply_script_line_message(const message_script_line &line);
    void apply_global_music_message(const message_global_music &music);
    void apply_chat_rejected_message(const message_chat_rejected &rejected);
    void apply_cooldown(const message_cooldown &cooldown);
    void apply_cooldown_batch(const void *data, std::size_t size);
    void apply_bot_list(const message_bot_list &list);
    void apply_bot_state(const message_bot_state &bot);
    void apply_bot_entry(const message_bot_entry &entry);
    void apply_bot_result(const message_bot_result &result);

    void handle_room_message(std::uint32_t type, const void *data,
                             std::size_t size);

  private:
    void dispatch_room_entry(msg type, const void *data, std::size_t size);
    void dispatch_room_script(msg type, const void *data, std::size_t size);
    void dispatch_room_bots(msg type, const void *data, std::size_t size);
    void dispatch_room_items(msg type, const void *data, std::size_t size);

    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_ROOM_H
