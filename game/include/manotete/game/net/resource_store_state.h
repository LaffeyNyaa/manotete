#ifndef MANOTETE_GAME_NET_RESOURCE_STORE_STATE_H
#define MANOTETE_GAME_NET_RESOURCE_STORE_STATE_H

#include <cstdint>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/stale_temp_sweep.h"

namespace manotete::game::net {
/// The verdict of one cache verification, produced by a worker.
struct cache_check {
    std::string path;
    bool valid = false;
    std::uint64_t size = 0;
};

/// The hand-over point between the main thread and the cache verifiers; the
/// jobs hold their own share, so a store destroyed mid-check leaks nothing.
struct cache_sink {
    std::mutex mutex;
    std::vector<cache_check> done;
};

/// One file being written to its `.part` sibling; the stream appends, so a
/// chunk must arrive at exactly the byte the transfer has reached.
struct partial_download {
    std::unique_ptr<std::ofstream> stream;
    std::string part;
    int owner = 0;
    std::uint32_t total = 0;
    std::uint64_t written = 0;
};

extern const std::uint32_t max_resource_chunks;

extern const std::uint64_t max_resource_bytes;

/// True when `rel` can only ever resolve to a name inside the cache.
bool is_safe_rel(std::string_view rel);

std::string_view extension_of(std::string_view rel);

/// The catalog index key for one row: the owner's bytes keep two providers of
/// the same name apart without a separator the name could contain.
std::string rel_key(std::uint32_t owner, std::string_view rel);

/// The store's whole state, shared between the catalog source and the download
/// source; the store class is its only owner.
struct resource_state {
    std::string cache_dir;
    engine::core::task_pool *workers = nullptr;
    std::shared_ptr<cache_sink> sink = std::make_shared<cache_sink>();

    /// Verdicts already known; a path is re-hashed only once per session.
    std::unordered_map<std::string, cache_check> checked;

    /// Paths whose verification is running, so a frame does not queue it
    /// twice.
    std::set<std::string> pending;

    /// The catalogued resources in the order add() produced them, which is the
    /// index every caller hands in; the class header hides the vector so the
    /// store stays its only owner.
    std::vector<resource_entry> entries;

    /// The file of one content being streamed to its `.part` sibling, keyed by
    /// the cache path it will land at.
    std::unordered_map<std::string, partial_download> partials;

    /// The announced bytes the partials above reserve from the budget.
    std::uint64_t partial_bytes = 0;

    /// Rows remembered from the last lookup. The mirrors ask the same
    /// (owner, rel) and digest hundreds of times per catalog burst, and a
    /// linear table made every burst quadratic. A recording survives a push
    /// because rows never move, and every removal rebuilds the tables; a
    /// digest swap is the one in-place change, so a lookup verifies the row
    /// matches its key before trusting the recording.
    mutable std::unordered_map<std::string, std::size_t> by_rel;

    mutable std::unordered_map<std::string, std::size_t> by_hash;

    void rebuild_indexes();

    /// Closes and deletes one partial, releasing its reservation. A renamed
    /// `.part` is already gone, and deleting an absent file is success.
    void drop_partial(const std::string &path);

    /// Drops every partial no remaining row still waits for, so a removal
    /// never strands an appended file that nothing will finish or clean.
    void prune_partials();

    /// Closes and deletes every partial, for a store that resets entirely.
    /// The stream dies through its owner so the buffer close never re-enters
    /// the iostream state machine a destructor cannot absorb.
    void drop_all_partials();

    [[nodiscard]] std::string cache_path(engine::core::const_byte_span hash,
                                         std::string_view rel) const;

    /// The name shape a partial download leaves: a cache file's own name plus
    /// `.part`, which is a 64-digit digest and an extension. Only a name that
    /// ends `.part` and carries no separator beyond the one in the folder it
    /// sits in is swept, so no cache file itself can ever match.
    /// @return The rule for a stale partial.
    static const data::stale_entry_rule &partial_rule();
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_RESOURCE_STORE_STATE_H
