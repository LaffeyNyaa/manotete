#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_VOICE_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_VOICE_H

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
class session_messages_voice {
  public:
    explicit session_messages_voice(session &owner);
    ~session_messages_voice();
    session_messages_voice(const session_messages_voice &) = delete;
    session_messages_voice &operator=(const session_messages_voice &) = delete;
    session_messages_voice(session_messages_voice &&) = delete;
    session_messages_voice &operator=(session_messages_voice &&) = delete;

    [[nodiscard]] bool voice_chunk_sound(const message_voice &message,
                                         std::size_t frame_count, bool last,
                                         std::size_t size) const;

    void handle_chat_line(const message_chat &chat);
    void handle_broadcast_line(const message_broadcast &broadcast);
    void handle_voice_chunk(const void *data, std::size_t size);
    void handle_voice_status_note(const void *data);

    void handle_chat_message(std::uint32_t type, const void *data,
                             std::size_t size);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_VOICE_H
