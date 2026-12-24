#ifndef MANOTETE_GAME_NET_SESSION_BOOT_H
#define MANOTETE_GAME_NET_SESSION_BOOT_H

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
class session_boot {
  public:
    explicit session_boot(session &owner);
    ~session_boot();
    session_boot(const session_boot &) = delete;
    session_boot &operator=(const session_boot &) = delete;
    session_boot(session_boot &&) = delete;
    session_boot &operator=(session_boot &&) = delete;

    [[nodiscard]] std::vector<std::string> snapshot_boot_paths() const;
    void submit_boot_hash(std::string_view path);
    void queue_boot_hashes();
    void start_voice();

    [[nodiscard]] bool publish_room_file(resource_kind kind,
                                         std::string_view rel);

    void publish_character_files(const data::character &character_data);
    void publish_prepared_roles();
    void publish_local_room();
    void bind_server();
    void prepare_roles();
    void connect_local();
    void wait_ready();
    void clone_host_voices();
    void advance_boot();
    [[nodiscard]] float boot_progress() const;
    [[nodiscard]] std::string_view boot_detail_key() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_BOOT_H
