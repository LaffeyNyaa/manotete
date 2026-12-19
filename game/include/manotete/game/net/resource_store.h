#ifndef MANOTETE_GAME_NET_RESOURCE_STORE_H
#define MANOTETE_GAME_NET_RESOURCE_STORE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol.h"

namespace manotete::engine::core {
class task_pool;
} // namespace manotete::engine::core

namespace manotete::game::net {
struct resource_entry {
    std::array<std::uint8_t, hash_size> hash{};
    std::uint32_t size = 0;
    std::uint32_t owner = 0;
    std::uint8_t kind = 0;
    bool available = false;

    /// The room's server already holds these bytes, so they may be requested;
    /// set from the catalog and updated by the server's readiness notice.
    bool fetchable = false;

    std::string rel;
    std::string path;

    /// A partial transfer lives on disk in a `.part` sibling of the cache
    /// file, never here: a host mirrors whole libraries and clients sync
    /// multi-megabyte files, so the buffer that used to hold the announced
    /// length is exactly what a serving room must not carry. The counters
    /// below describe the transfer; the bytes are on disk.
    std::uint32_t incoming_chunks = 0;

    std::uint32_t incoming_chunk_count = 0;
    std::uint32_t incoming_bytes = 0;
};

/// Tracks which shared resources are cached locally and downloads the rest.
class resource_store {
  public:
    /// `workers` re-hashes cache files before they may count as content; it
    /// must outlive the store, because a check still running reads its sink.
    resource_store(std::string_view user_dir, engine::core::task_pool *workers);

    ~resource_store();
    resource_store(const resource_store &) = delete;
    resource_store &operator=(const resource_store &) = delete;
    resource_store(resource_store &&) = delete;
    resource_store &operator=(resource_store &&) = delete;

    std::optional<int> add(engine::core::const_byte_span hash,
                           std::uint32_t size, resource_kind kind,
                           std::uint32_t owner, std::string_view rel);

    [[nodiscard]] std::optional<int> find(std::uint32_t owner,
                                          std::string_view rel) const;

    [[nodiscard]] std::optional<int>
    find_hash(engine::core::const_byte_span hash) const;

    resource_entry *at(std::size_t index);

    /// The catalogued entries in the order add() produced them, which is also
    /// the index every caller hands in; the vector itself stays inside the
    /// store, so inspecting the catalog cannot reorder or extend it.
    [[nodiscard]] std::span<const resource_entry> entries() const;

    [[nodiscard]] const resource_entry *find_rel(std::uint32_t owner,
                                                 std::string_view rel) const;

    [[nodiscard]] std::string cache_file(engine::core::const_byte_span hash,
                                         std::string_view rel) const;

    /// Whether the cache already holds exactly this content. A file that
    /// merely has the announced length is not trusted: a worker re-hashes it
    /// before the entry may count, so the first call starts that check and
    /// answers false, and pump() promotes the entry once the digest matches.
    /// A damaged file of the right size therefore stays a miss and is replaced
    /// by the download.
    bool cache_hit(engine::core::const_byte_span hash, std::string_view rel,
                   std::uint32_t size);

    /// Applies the cache checks the workers finished; call once per frame
    /// before availability is consulted.
    void pump();

    /// Records that the cache file for this content was verified elsewhere, so
    /// a fresh verdict replaces a damaged one and the file is not hashed a
    /// second time.
    void note_verified(engine::core::const_byte_span hash, std::string_view rel,
                       std::uint32_t size);

    /// Writes bytes that were just hashed against `hash` into this content's
    /// cache file and records the verdict, returning its path, or an empty
    /// string when the digest does not match or the write fails. A downloaded
    /// file and the serving room's received upload both land here, so neither
    /// path can start trusting a file the other one would have rejected.
    std::string store_verified(engine::core::const_byte_span hash,
                               std::string_view rel,
                               const std::vector<std::uint8_t> &bytes);

    /// Whether a cache file is still being verified, so a miss may not be
    /// final yet.
    [[nodiscard]] bool checking() const;

    /// Whether this resource's cache file is the one a running check covers,
    /// so a client can wait for the verdict instead of downloading bytes that
    /// are already present.
    [[nodiscard]] bool cache_check_pending(engine::core::const_byte_span hash,
                                           std::string_view rel) const;

    /// Whether chunks of this entry are being received right now.
    [[nodiscard]] bool downloading(int index) const;

    /// The first entry receiving chunks right now, or nothing: one pass over
    /// the catalog, because the loading screens ask which download to show
    /// every frame and an index-by-index probe scans just as long.
    [[nodiscard]] std::optional<std::size_t> first_downloading() const;

    /// Drops a partial download, so a rejected or restarted transfer starts
    /// over instead of being skipped as still in progress.
    void reset_download(int index);

    void set_path(int index, std::string_view path);
    void remove_owner(std::uint32_t owner);
    void clear();

    /// Recomputes availability from the cache directory.
    void refresh();

    /// How many resources are still missing; the room only accepts peers
    /// whose report of this count reaches zero, and nothing is exempt.
    [[nodiscard]] std::uint32_t missing_count() const;

    [[nodiscard]] std::uint64_t total_bytes() const;
    [[nodiscard]] std::uint64_t available_bytes() const;

    /// Bytes present so far, counting the received part of a chunked download
    /// as it arrives, so the sync progress advances continuously instead of
    /// jumping once per finished file.
    [[nodiscard]] std::uint64_t received_bytes() const;

    bool begin_download(int index, std::uint32_t chunk_count,
                        std::uint32_t total_size);

    bool receive_chunk(int index, const resource_chunk_header &chunk,
                       std::uint32_t offset, engine::core::const_byte_span data,
                       bool *out_completed);

  private:
    std::unique_ptr<struct resource_state> impl_;
};

bool hash_equals(engine::core::const_byte_span left,
                 engine::core::const_byte_span right);

/// A content digest as a lookup key: the raw bytes, so neither side of a
/// catalog index has to hex-encode a digest it already holds.
std::string digest_key(engine::core::const_byte_span hash);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_RESOURCE_STORE_H
