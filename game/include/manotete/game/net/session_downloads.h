#ifndef MANOTETE_GAME_NET_SESSION_DOWNLOADS_H
#define MANOTETE_GAME_NET_SESSION_DOWNLOADS_H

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
class session_downloads {
  public:
    explicit session_downloads(session &owner);
    ~session_downloads();
    session_downloads(const session_downloads &) = delete;
    session_downloads &operator=(const session_downloads &) = delete;
    session_downloads(session_downloads &&) = delete;
    session_downloads &operator=(session_downloads &&) = delete;

    [[nodiscard]] bool is_preview_resource(const resource_entry &entry) const;
    [[nodiscard]] bool download_active() const;
    [[nodiscard]] std::optional<int> active_download_index() const;
    [[nodiscard]] bool need_pending(engine::core::const_byte_span hash) const;
    void prune_pending_downloads();
    void retry_pending_downloads(std::uint64_t now);
    void resolve_library_entries();
    void request_downloads(bool preview_only);
    void report_catalog_state();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_DOWNLOADS_H
