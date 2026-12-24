#ifndef MANOTETE_GAME_NET_SESSION_MESSAGES_CATALOG_H
#define MANOTETE_GAME_NET_SESSION_MESSAGES_CATALOG_H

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
class session_messages_catalog {
  public:
    explicit session_messages_catalog(session &owner);
    ~session_messages_catalog();
    session_messages_catalog(const session_messages_catalog &) = delete;

    session_messages_catalog &
    operator=(const session_messages_catalog &) = delete;

    session_messages_catalog(session_messages_catalog &&) = delete;
    session_messages_catalog &operator=(session_messages_catalog &&) = delete;

    void resolve_catalog_entry(const message_catalog_entry &entry);

    [[nodiscard]] std::optional<int>
    chunk_target(engine::core::const_byte_span hash) const;

    void apply_catalog_batch(const void *data, std::size_t size);

    void apply_catalog_end([[maybe_unused]] const void *data,
                           [[maybe_unused]] std::size_t size);

    void apply_catalog_remove(const message_catalog_remove &remove);
    void apply_upload_request(const message_upload_request &request);

    void apply_upload_done([[maybe_unused]] const void *data,
                           [[maybe_unused]] std::size_t size);

    void apply_resource_ready(const message_resource_ready &ready);

    void apply_resource_part(const message_resource_part &part,
                             const std::uint8_t *body, std::size_t body_size);

    [[nodiscard]] bool handle_catalog_room_message(std::uint32_t type,
                                                   const void *data,
                                                   std::size_t size);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_MESSAGES_CATALOG_H
