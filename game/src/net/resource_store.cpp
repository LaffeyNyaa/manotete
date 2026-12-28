#include "manotete/game/net/resource_store.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/resource_store_state.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
constexpr std::uint32_t max_resource_chunks = 4096U;

constexpr std::uint64_t max_resource_bytes =
    static_cast<std::uint64_t>(chunk_size) * max_resource_chunks;

void resource_state::rebuild_indexes() {
    by_rel.clear();
    by_hash.clear();

    for (std::size_t index = 0; index < entries.size(); ++index) {
        const resource_entry &entry = entries.at(index);

        by_rel.insert_or_assign(rel_key(entry.owner, entry.rel), index);

        by_hash.emplace(digest_key(std::as_bytes(std::span(entry.hash))),
                        index);
    }
}

void resource_state::drop_partial(const std::string &path) {
    const auto found = partials.find(path);

    if (found == partials.end()) {
        return;
    }

    partial_bytes -= found->second.total;
    found->second.stream->close();
    engine::platform::file::file_io::remove_quiet(found->second.part);
    partials.erase(found);
}

void resource_state::prune_partials() {
    std::vector<std::string> doomed;

    for (const auto &partial : partials) {
        bool wanted = false;

        for (const resource_entry &entry : entries) {
            if (!entry.available &&
                cache_path(std::as_bytes(std::span(entry.hash)), entry.rel) ==
                    partial.first) {
                wanted = true;
                break;
            }
        }

        if (!wanted) {
            doomed.push_back(partial.first);
        }
    }

    for (const std::string &path : doomed) {
        drop_partial(path);
    }
}

void resource_state::drop_all_partials() {
    for (auto &partial : partials) {
        partial.second.stream.reset();
        engine::platform::file::file_io::remove_quiet(partial.second.part);
    }

    partials.clear();
    partial_bytes = 0;
}

std::string resource_state::cache_path(engine::core::const_byte_span hash,
                                       std::string_view rel) const {
    if (!is_safe_rel(rel)) {
        return {};
    }

    engine::core::sha256_digest sha;
    wire_writer::store_hash(hash, sha);

    return std::format("{}/{}{}", cache_dir, engine::core::sha256_hex(sha),
                       extension_of(rel));
}

const data::stale_entry_rule &resource_state::partial_rule() {
    static const data::stale_entry_rule rule{
        .prefix = "",
        .marker = "",
        .suffix = ".part",
        .token_length = 0U,
        .head_token_length = 64U,
        .directory = false,
        .min_age_seconds = 3600,
    };

    return rule;
}

resource_store::resource_store(std::string_view user_dir,
                               engine::core::task_pool *workers)
    : impl_(std::make_unique<resource_state>()) {
    impl_->cache_dir = engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = user_dir, .name = "cache"}),
        .name = "resource_store",
    });

    impl_->workers = workers;

    // A download killed before its rename leaves its `.part` sibling behind
    // with no owner to drop it. The sweep runs once per launch, reaches only a
    // name ending in `.part` directly inside this store's own cache directory,
    // and skips anything younger than an hour so a second instance's live
    // transfer survives; a `.part` this instance holds is created later.
    std::ignore = data::stale_temp_sweep::sweep(impl_->cache_dir,
                                                resource_state::partial_rule());
}

resource_store::~resource_store() {
    // A store destroyed mid-transfer must not leave the appended halves of its
    // `.part` files behind: the rename only happens on a verified whole. The
    // cleanup pre-built every path it touches, so it cannot allocate and the
    // destructor has nothing to catch.
    impl_->drop_all_partials();
}

std::optional<int> resource_store::find(std::uint32_t owner,
                                        std::string_view rel) const {
    resource_state &api = *impl_;
    const std::string key = rel_key(owner, rel);

    const auto recorded = api.by_rel.find(key);

    if (recorded != api.by_rel.end() && recorded->second < api.entries.size()) {
        const resource_entry &entry = api.entries.at(recorded->second);

        if (entry.owner == owner && entry.rel == rel) {
            return static_cast<int>(recorded->second);
        }
    }

    for (std::size_t index = 0; index < api.entries.size(); ++index) {
        const resource_entry &entry = impl_->entries.at(index);

        if (entry.owner == owner && entry.rel == rel) {
            api.by_rel.insert_or_assign(key, index);
            return static_cast<int>(index);
        }
    }

    return {};
}

std::optional<int>
resource_store::find_hash(const engine::core::const_byte_span hash) const {
    resource_state &api = *impl_;
    const std::string key = digest_key(hash);

    const auto recorded = api.by_hash.find(key);

    if (recorded != api.by_hash.end() &&
        recorded->second < api.entries.size()) {
        const resource_entry &entry = api.entries.at(recorded->second);

        if (hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            return static_cast<int>(recorded->second);
        }
    }

    for (std::size_t index = 0; index < api.entries.size(); ++index) {
        if (hash_equals(std::as_bytes(std::span(impl_->entries.at(index).hash)),
                        hash)) {
            api.by_hash.emplace(key, index);
            return static_cast<int>(index);
        }
    }

    return {};
}

const resource_entry *resource_store::find_rel(std::uint32_t owner,
                                               std::string_view rel) const {
    const std::optional<int> index = find(owner, rel);

    if (!index.has_value()) {
        return nullptr;
    }

    return &impl_->entries.at(static_cast<std::size_t>(*index));
}

std::optional<int> resource_store::add(const engine::core::const_byte_span hash,
                                       std::uint32_t size, resource_kind kind,
                                       std::uint32_t owner,
                                       std::string_view rel) {
    if (hash.size() != hash_size || !is_safe_rel(rel) ||
        static_cast<std::uint64_t>(size) > max_resource_bytes) {
        return {};
    }

    resource_state &api = *impl_;
    const auto wire_kind = static_cast<std::uint8_t>(kind);
    const std::optional<int> existing = find(owner, rel);

    if (existing.has_value()) {
        const auto row = static_cast<std::size_t>(*existing);
        resource_entry &entry = api.entries.at(row);

        if (entry.size == size && entry.kind == wire_kind &&
            hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            return existing;
        }

        // The content swapped: whatever was being streamed for the old digest
        // is dead, and the row moves to a different table key.
        api.drop_partial(
            api.cache_path(std::as_bytes(std::span(entry.hash)), entry.rel));

        const std::string stale =
            digest_key(std::as_bytes(std::span(entry.hash)));

        wire_writer::store_hash(hash, entry.hash);
        entry.size = size;
        entry.kind = wire_kind;
        entry.available = false;
        entry.fetchable = false;
        entry.incoming_chunks = 0;
        entry.incoming_bytes = 0;
        entry.incoming_chunk_count = 0;
        entry.path.clear();

        const auto held = api.by_hash.find(stale);

        if (held != api.by_hash.end() && held->second == row) {
            api.by_hash.erase(held);
        }

        api.by_hash.insert_or_assign(digest_key(hash), row);

        if (cache_hit(hash, rel, size)) {
            entry.available = true;
            entry.path = api.cache_path(hash, rel);
        }

        return existing;
    }

    resource_entry entry;
    wire_writer::store_hash(hash, entry.hash);
    entry.size = size;
    entry.owner = owner;
    entry.kind = wire_kind;
    entry.rel = std::string(rel);

    if (cache_hit(hash, rel, size)) {
        entry.available = true;
        entry.path = api.cache_path(hash, rel);
    }

    api.entries.push_back(std::move(entry));

    const std::size_t row = api.entries.size() - 1;
    api.by_rel.insert_or_assign(rel_key(owner, rel), row);
    api.by_hash.emplace(digest_key(hash), row);

    return static_cast<int>(row);
}

resource_entry *resource_store::at(std::size_t index) {
    if (index >= impl_->entries.size()) {
        return nullptr;
    }

    return &impl_->entries.at(index);
}

std::span<const resource_entry> resource_store::entries() const {
    return impl_->entries;
}

std::string resource_store::cache_file(const engine::core::const_byte_span hash,
                                       std::string_view rel) const {
    return impl_->cache_path(hash, rel);
}

bool resource_store::cache_hit(const engine::core::const_byte_span hash,
                               std::string_view rel, std::uint32_t size) {
    const std::string path = impl_->cache_path(hash, rel);

    if (path.empty()) {
        return false;
    }

    resource_state &api = *impl_;

    // The remembered verdict answers before the disk is consulted: a poller
    // that revisits every waiting resource would otherwise stat each one on
    // every call, and a file this session already hashed cannot silently
    // change shape.
    if (const auto found = api.checked.find(path); found != api.checked.end()) {
        return found->second.valid && found->second.size == size;
    }

    const std::optional<std::size_t> cached =
        engine::platform::file::file_io::size(path);

    if (!cached.has_value() || *cached != size) {
        return false;
    }

    if (api.pending.contains(path) || api.workers == nullptr) {
        return false;
    }

    engine::core::sha256_digest digest;
    wire_writer::store_hash(hash, digest);

    auto sink = api.sink;

    // The task pool copies and destroys a submitted closure on a worker
    // where nothing may throw, so the path travels as shared storage.
    auto want_path = std::make_shared<std::string>(path);

    const bool submitted = api.workers->submit({
        .work =
            [sink, want_path, digest] {
                // The worker thread has no caller to unwind into, so nothing
                // it runs may escape here; a lost verdict only leaves the path
                // unchecked, and the next need re-verifies or downloads the
                // file.
                cache_check check;

                try {
                    check.path = *want_path;

                    // A digest taken now is the only proof the file still
                    // carries the announced bytes; the length alone proves
                    // nothing.
                    try {
                        const std::vector<std::uint8_t> bytes =
                            engine::platform::file::file_io::read(*want_path);

                        check.size = bytes.size();

                        const engine::core::sha256_digest actual =
                            engine::core::sha256(bytes.data(), bytes.size());

                        check.valid = actual == digest;
                    } catch (const std::exception &) {
                        check.valid = false;
                    }

                    const std::scoped_lock lock(sink->mutex);
                    sink->done.push_back(std::move(check));
                } catch (...) {
                    check.valid = false;
                }
            },
        .discard = {},
    });

    if (submitted) {
        api.pending.insert(path);
    }

    return false;
}

void resource_store::pump() {
    resource_state &api = *impl_;
    std::vector<cache_check> done;

    {
        const std::scoped_lock lock(api.sink->mutex);
        done.swap(api.sink->done);
    }

    bool gained = false;

    for (cache_check &check : done) {
        // A download that finished meanwhile already proved the bytes; its
        // verdict replaces anything a check read before the write.
        if (api.pending.erase(check.path) == 0) {
            continue;
        }

        gained = gained || check.valid;

        api.checked.insert_or_assign(check.path, std::move(check));
    }

    if (api.workers != nullptr) {
        while (api.workers->poll()) {
        }
    }

    if (!gained) {
        return;
    }

    for (resource_entry &entry : impl_->entries) {
        if (entry.available) {
            continue;
        }

        const std::string path =
            api.cache_path(std::as_bytes(std::span(entry.hash)), entry.rel);

        if (path.empty()) {
            continue;
        }

        const auto found = api.checked.find(path);

        if (found == api.checked.end() || !found->second.valid ||
            found->second.size != entry.size) {
            continue;
        }

        entry.available = true;
        entry.path = path;
    }
}

bool resource_store::checking() const { return !impl_->pending.empty(); }

bool resource_store::cache_check_pending(
    const engine::core::const_byte_span hash, std::string_view rel) const {
    const std::string path = impl_->cache_path(hash, rel);
    return !path.empty() && impl_->pending.contains(path);
}

void resource_store::note_verified(const engine::core::const_byte_span hash,
                                   std::string_view rel, std::uint32_t size) {
    const std::string path = impl_->cache_path(hash, rel);

    if (path.empty()) {
        return;
    }

    cache_check check;
    check.path = path;
    check.valid = true;
    check.size = size;

    impl_->checked.insert_or_assign(path, std::move(check));
    impl_->pending.erase(path);
}

std::string
resource_store::store_verified(const engine::core::const_byte_span hash,
                               std::string_view rel,
                               const std::vector<std::uint8_t> &bytes) {
    std::string path = impl_->cache_path(hash, rel);

    if (path.empty()) {
        return {};
    }

    const engine::core::sha256_digest digest =
        engine::core::sha256(bytes.data(), bytes.size());

    if (!hash_equals(hash, std::as_bytes(std::span(digest)))) {
        return {};
    }

    if (const std::size_t slash = path.find_last_of('/');
        slash != std::string::npos) {
        engine::platform::file::file_io::make_dir(path.substr(0, slash));
    }

    // The cache is shared by every window on the machine, so a resource arrives
    // through a staging sibling: two instances downloading the same one would
    // otherwise interleave their writes into a corrupt cache file. A failure
    // leaves whatever valid copy already sits at `path` untouched.
    try {
        engine::platform::file::file_io::write_atomic(path, bytes.data(),
                                                      bytes.size());
    } catch (const std::exception &) {
        return {};
    }

    note_verified(hash, rel, static_cast<std::uint32_t>(bytes.size()));

    return path;
}

void resource_store::set_path(int index, std::string_view path) {
    resource_entry *entry = at(static_cast<std::size_t>(index));

    if (entry == nullptr || path.empty()) {
        return;
    }

    entry->path.assign(path);
    entry->available = true;
}

void resource_store::remove_owner(std::uint32_t owner) {
    std::erase_if(impl_->entries, [owner](const resource_entry &entry) {
        return entry.owner == owner;
    });

    impl_->entries.shrink_to_fit();

    // Rows shifted, so every recording is meaningless until rebuilt, and a
    // file nobody's catalog asked for any more is dropped by the scan.
    impl_->prune_partials();

    impl_->rebuild_indexes();
}

void resource_store::clear() {
    impl_->drop_all_partials();
    impl_->by_rel.clear();
    impl_->by_hash.clear();
    impl_->entries.clear();
}

void resource_store::refresh() {
    for (resource_entry &entry : impl_->entries) {
        if (entry.available) {
            continue;
        }

        if (cache_hit(std::as_bytes(std::span(entry.hash)), entry.rel,
                      entry.size)) {
            entry.available = true;

            entry.path = impl_->cache_path(std::as_bytes(std::span(entry.hash)),
                                           entry.rel);
        }
    }
}

std::uint32_t resource_store::missing_count() const {
    const auto missing_entry = [](const resource_entry &entry) {
        return !entry.available;
    };

    return static_cast<std::uint32_t>(
        std::ranges::count_if(impl_->entries, missing_entry));
}

std::uint64_t resource_store::total_bytes() const {
    return std::accumulate(
        impl_->entries.begin(), impl_->entries.end(), std::uint64_t{0},
        [](std::uint64_t total, const resource_entry &entry) {
            return total + entry.size;
        });
}

std::uint64_t resource_store::available_bytes() const {
    return std::accumulate(
        impl_->entries.begin(), impl_->entries.end(), std::uint64_t{0},
        [](std::uint64_t total, const resource_entry &entry) {
            return entry.available ? total + entry.size : total;
        });
}

std::uint64_t resource_store::received_bytes() const {
    return std::accumulate(
        impl_->entries.begin(), impl_->entries.end(), std::uint64_t{0},
        [](std::uint64_t total, const resource_entry &entry) {
            return total +
                   (entry.available ? entry.size : entry.incoming_bytes);
        });
}
} // namespace manotete::game::net
