#ifndef MANOTETE_GAME_NET_SESSION_ROOM_H
#define MANOTETE_GAME_NET_SESSION_ROOM_H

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
class session_room {
  public:
    explicit session_room(session &owner);
    ~session_room();
    session_room(const session_room &) = delete;
    session_room &operator=(const session_room &) = delete;
    session_room(session_room &&) = delete;
    session_room &operator=(session_room &&) = delete;

    [[nodiscard]] std::optional<int>
    mirrored_index(const server_catalog_entry &entry,
                   std::span<const resource_entry> mirrored) const;

    void set_error(std::string_view key);
    void apply_global_music(std::uint32_t index);
    void apply_room_state(const message_room_state &state);
    void serve_room();
    void restore_history(const message_history_line *lines, std::size_t count);
    void handle_chat(const message_chat &chat);

    [[nodiscard]] std::string repair_inbound_text(std::uint32_t speaker,
                                                  std::string_view text) const;

    void handle_chat_rejected(
        [[maybe_unused]] const message_chat_rejected &rejected);

    [[nodiscard]] std::uint32_t self_resource_owner() const;
    void refresh_role_previews();

    [[nodiscard]] std::string_view error_text() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_ROOM_H
