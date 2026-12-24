#ifndef MANOTETE_GAME_NET_SERVER_CATALOG_H
#define MANOTETE_GAME_NET_SERVER_CATALOG_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/net/boot_digests.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/script_host.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_types.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room.h"

namespace manotete::game::net {
/// The catalog, resources and upload/read buffers of a serving room.
class server_catalog {
  public:
    server_catalog();
    ~server_catalog();
    server_catalog(const server_catalog &) = delete;
    server_catalog &operator=(const server_catalog &) = delete;
    server_catalog(server_catalog &&) = delete;
    server_catalog &operator=(server_catalog &&) = delete;

    std::vector<server_catalog_entry> &catalog();
    [[nodiscard]] const std::vector<server_catalog_entry> &catalog() const;

    std::vector<server_resource> &resources();
    [[nodiscard]] const std::vector<server_resource> &resources() const;

    /// The open read handles of the files the room is streaming, keyed by path:
    /// reopening a cached file per chunk let the open cost dominate an
    /// eight-megabyte resource, and two peers asking for the same file share
    /// one handle because every read seeks before it reads.
    std::unordered_map<std::string,
                       std::unique_ptr<engine::platform::file::stream>> &
    stream_handles();

    [[nodiscard]] const std::unordered_map<
        std::string, std::unique_ptr<engine::platform::file::stream>> &
    stream_handles() const;

    /// Bytes the room reserves across every partial upload right now; a file
    /// is reserved before its provider is asked, so a second provider cannot
    /// claim the budget the first one's buffer needs.
    std::size_t &upload_bytes();

    [[nodiscard]] const std::size_t &upload_bytes() const;

    /// The last time the log reported an unavailable resource a peer asked for;
    /// a client repeats its request until the transfer starts, so one line per
    /// interval says the same thing without flooding the log.
    std::uint64_t &need_warn_ticks();

    [[nodiscard]] const std::uint64_t &need_warn_ticks() const;

    /// The last time the log reported a cached file that could not be read; a
    /// client retries that transfer, so the warning follows the same interval
    /// instead of repeating every retry.
    std::uint64_t &read_warn_ticks();

    [[nodiscard]] const std::uint64_t &read_warn_ticks() const;

    /// The last time the room pruned unreferenced resources.
    std::uint64_t &reclaim_ticks();

    [[nodiscard]] const std::uint64_t &reclaim_ticks() const;

    /// Catalog and resource rows remembered from the last lookup, the way the
    /// client mirrors the room's catalog: re-scanning a table the size of a
    /// whole library once per offered file made every catalog burst quadratic.
    /// Rows shift when a peer's rows are pruned, so a recording only counts
    /// while its row still matches the key, and those two bulk removals
    /// rebuild the tables outright.
    std::unordered_map<std::string, std::size_t> &catalog_rows();

    [[nodiscard]] std::unordered_map<std::string, std::size_t> &
    catalog_rows() const;

    std::unordered_map<std::string, std::size_t> &resource_rows();

    [[nodiscard]] std::unordered_map<std::string, std::size_t> &
    resource_rows() const;

    std::mutex &reads_mutex();
    [[nodiscard]] const std::mutex &reads_mutex() const;

    std::vector<std::shared_ptr<resource_read>> &reads_done();

    [[nodiscard]] const std::vector<std::shared_ptr<resource_read>> &
    reads_done() const;

    std::vector<std::shared_ptr<resource_read>> &reads_running();

    [[nodiscard]] const std::vector<std::shared_ptr<resource_read>> &
    reads_running() const;

    /// Host files hashing on a worker for publish_local_file; the main thread
    /// registers them in the room's catalog before the next update pass.
    std::mutex &local_publish_mutex();

    [[nodiscard]] const std::mutex &local_publish_mutex() const;

    std::deque<local_publish_result> &local_publish_done();

    [[nodiscard]] const std::deque<local_publish_result> &
    local_publish_done() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_CATALOG_H
