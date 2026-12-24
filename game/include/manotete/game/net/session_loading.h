#ifndef MANOTETE_GAME_NET_SESSION_LOADING_H
#define MANOTETE_GAME_NET_SESSION_LOADING_H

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
class session_loading {
  public:
    explicit session_loading(session &owner);
    ~session_loading();
    session_loading(const session_loading &) = delete;
    session_loading &operator=(const session_loading &) = delete;
    session_loading(session_loading &&) = delete;
    session_loading &operator=(session_loading &&) = delete;

    void wait_detail(char *detail, std::size_t capacity);
    [[nodiscard]] bool sync_transfer_active() const;
    [[nodiscard]] std::string_view sync_asset_label() const;
    void format_sync_stats(char *detail, std::size_t capacity) const;
    [[nodiscard]] float load_phase_target(std::uint32_t pending) const;
    [[nodiscard]] std::string_view load_phase_key(std::uint32_t pending) const;

    void wait_progress(std::string_view &title, char *detail,
                       std::size_t capacity);

    void note_voice_failure();
    void update_progress();
    void update_speed(std::uint64_t now);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_LOADING_H
