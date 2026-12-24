#ifndef MANOTETE_GAME_NET_SESSION_VOICE_H
#define MANOTETE_GAME_NET_SESSION_VOICE_H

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
class session_voice {
  public:
    explicit session_voice(session &owner);
    ~session_voice();
    session_voice(const session_voice &) = delete;
    session_voice &operator=(const session_voice &) = delete;
    session_voice(session_voice &&) = delete;
    session_voice &operator=(session_voice &&) = delete;

    [[nodiscard]] const retained_voice *
    find_retained_voice(std::uint32_t utterance) const;

    [[nodiscard]] bool start_history_clip();

    [[nodiscard]] bool retain_voice_chunk(std::uint32_t utterance,
                                          std::span<const float> samples,
                                          int sample_rate, bool last);

    [[nodiscard]] bool history_voice_available(std::uint32_t utterance) const;
    void play_history_voice(std::uint32_t utterance);
    void stop_history_voice();
    [[nodiscard]] bool history_voice_playing() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_VOICE_H
