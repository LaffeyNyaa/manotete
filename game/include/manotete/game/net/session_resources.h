#ifndef MANOTETE_GAME_NET_SESSION_RESOURCES_H
#define MANOTETE_GAME_NET_SESSION_RESOURCES_H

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
class session_resources {
  public:
    explicit session_resources(session &owner);
    ~session_resources();
    session_resources(const session_resources &) = delete;
    session_resources &operator=(const session_resources &) = delete;
    session_resources(session_resources &&) = delete;
    session_resources &operator=(session_resources &&) = delete;

    void send_bulk(msg type, const void *data, std::size_t size);
    void send_offer(const offer_job &job);

    void offer_character_data(const data::character &character_data,
                              std::uint32_t owner);

    void offer_character();
    void offer_prepared();
    void offer_map();

    void enqueue_offer(std::string_view rel, std::string path,
                       resource_kind kind, std::uint32_t owner);

    void queue_offer(std::string_view rel, resource_kind kind,
                     std::uint32_t owner);

    void queue_offer_path(std::string_view rel, std::string_view path,
                          resource_kind kind, std::uint32_t owner);

    [[nodiscard]] std::string_view resource_path(std::uint32_t owner,
                                                 std::string_view rel) const;

    [[nodiscard]] std::optional<std::shared_ptr<offer_job>> pop_done_job();
    void collect_offer(const std::shared_ptr<offer_job> &job);
    void pump_offers();
    void queue_manifest();
    void send_upload_chunks();

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SESSION_RESOURCES_H
