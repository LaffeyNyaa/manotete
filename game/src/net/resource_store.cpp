#include "manotete/game/net/resource_store.h"

#include <algorithm>
#include <exception>
#include <format>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"

namespace manotete::game::net {
namespace {
constexpr std::size_t max_extension_length = 16;
constexpr std::uint32_t max_resource_chunks = 4096U;

constexpr std::uint64_t max_resource_bytes =
    static_cast<std::uint64_t>(chunk_size) * max_resource_chunks;

bool is_extension_char(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9');
}

std::string_view extension_of(std::string_view rel) {
    const std::size_t dot = rel.find_last_of('.');

    if (dot == std::string_view::npos || dot + 1 >= rel.size() ||
        rel.size() - dot > max_extension_length) {
        return {};
    }

    for (std::size_t index = dot + 1; index < rel.size(); ++index) {
        if (!is_extension_char(rel.at(index))) {
            return {};
        }
    }

    return rel.substr(dot);
}

/** True when `rel` can only ever resolve to a name inside the cache. */
bool is_safe_rel(std::string_view rel) {
    if (rel.empty() || rel.size() > rel_capacity || rel.front() == '/' ||
        rel.back() == '/') {
        return false;
    }

    std::size_t start = 0;

    while (start < rel.size()) {
        const std::size_t end = rel.find('/', start);

        const std::size_t length =
            end == std::string_view::npos ? rel.size() - start : end - start;

        if (length == 0) {
            return false;
        }

        bool all_dots = true;

        for (std::size_t index = start; index < start + length; ++index) {
            const char ch = rel.at(index);

            if (ch == '\\' || ch == ':' || ch == '\0') {
                return false;
            }

            if (ch != '.') {
                all_dots = false;
            }
        }

        if (all_dots) {
            return false;
        }

        if (end == std::string_view::npos) {
            break;
        }

        start = end + 1;
    }

    return true;
}

/** The verdict of one cache verification, produced by a worker. */
struct cache_check {
    std::string path;
    bool valid = false;
    std::uint64_t size = 0;
};

/** The hand-over point between the main thread and the cache verifiers; the
    jobs hold their own share, so a store destroyed mid-check leaks nothing. */
struct cache_sink {
    std::mutex mutex;
    std::vector<cache_check> done;
};
} // namespace

struct resource_store::impl {
    std::string cache_dir;
    engine::core::task_pool *workers = nullptr;
    std::shared_ptr<cache_sink> sink = std::make_shared<cache_sink>();

    /** Verdicts already known; a path is re-hashed only once per session. */
    std::unordered_map<std::string, cache_check> checked;

    /** Paths whose verification is running, so a frame does not queue it
        twice. */
    std::set<std::string> pending;

    /** The catalogued resources in the order add() produced them, which is the
        index every caller hands in; the class header hides the vector so the
        store stays its only owner. */
    std::vector<resource_entry> entries;

    [[nodiscard]] std::string cache_path(engine::core::const_byte_span hash,
                                         std::string_view rel) const {
        if (!is_safe_rel(rel)) {
            return {};
        }

        engine::core::sha256_digest sha;
        hash_store(hash, sha);

        return std::format("{}/{}{}", cache_dir, engine::core::sha256_hex(sha),
                           extension_of(rel));
    }
};

resource_store::resource_store(std::string_view user_dir,
                               engine::core::task_pool *workers)
    : impl_(std::make_unique<impl>()) {
    impl_->cache_dir = engine::platform::file::join(
        engine::platform::file::join(user_dir, "cache"), "resource_store");

    impl_->workers = workers;
}

resource_store::~resource_store() = default;

bool hash_equals(const engine::core::const_byte_span left,
                 const engine::core::const_byte_span right) {
    return left.size() == hash_size && right.size() == hash_size &&
           SDL_memcmp(left.data(), right.data(), hash_size) == 0;
}

std::optional<int> resource_store::find(std::uint32_t owner,
                                        std::string_view rel) const {
    for (std::size_t index = 0; index < impl_->entries.size(); ++index) {
        const resource_entry &entry = impl_->entries.at(index);

        if (entry.owner == owner && entry.rel == rel) {
            return static_cast<int>(index);
        }
    }

    return {};
}

std::optional<int>
resource_store::find_hash(const engine::core::const_byte_span hash) const {
    for (std::size_t index = 0; index < impl_->entries.size(); ++index) {
        if (hash_equals(std::as_bytes(std::span(impl_->entries.at(index).hash)),
                        hash)) {
            return static_cast<int>(index);
        }
    }

    return {};
}

const resource_entry *resource_store::find_rel(std::uint32_t owner,
                                               std::string_view rel) const {
    for (const resource_entry &entry : impl_->entries) {
        if (entry.owner == owner && entry.rel == rel) {
            return &entry;
        }
    }

    return nullptr;
}

std::optional<int> resource_store::add(const engine::core::const_byte_span hash,
                                       std::uint32_t size, resource_kind kind,
                                       std::uint32_t owner,
                                       std::string_view rel) {
    if (hash.size() != hash_size || !is_safe_rel(rel) ||
        static_cast<std::uint64_t>(size) > max_resource_bytes) {
        return {};
    }

    const auto wire_kind = static_cast<std::uint8_t>(kind);
    const std::optional<int> existing = find(owner, rel);

    if (existing.has_value()) {
        resource_entry &entry =
            impl_->entries.at(static_cast<std::size_t>(*existing));

        if (entry.size == size && entry.kind == wire_kind &&
            hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            return existing;
        }

        hash_store(hash, entry.hash);
        entry.size = size;
        entry.kind = wire_kind;
        entry.available = false;
        entry.fetchable = false;
        entry.incoming.clear();
        entry.incoming_chunks = 0;
        entry.incoming_bytes = 0;
        entry.incoming_chunk_count = 0;
        entry.path.clear();

        if (cache_hit(hash, rel, size)) {
            entry.available = true;
            entry.path = impl_->cache_path(hash, rel);
        }

        return existing;
    }

    resource_entry entry;
    hash_store(hash, entry.hash);
    entry.size = size;
    entry.owner = owner;
    entry.kind = wire_kind;
    entry.rel = std::string(rel);

    if (cache_hit(hash, rel, size)) {
        entry.available = true;
        entry.path = impl_->cache_path(hash, rel);
    }

    impl_->entries.push_back(std::move(entry));
    return static_cast<int>(impl_->entries.size() - 1);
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

    const std::optional<std::size_t> cached =
        engine::platform::file::size(path);

    if (!cached.has_value() || *cached != size) {
        return false;
    }

    impl &api = *impl_;

    if (const auto found = api.checked.find(path); found != api.checked.end()) {
        return found->second.valid && found->second.size == size;
    }

    if (api.pending.contains(path) || api.workers == nullptr) {
        return false;
    }

    engine::core::sha256_digest digest;
    hash_store(hash, digest);

    auto sink = api.sink;

    /** The task pool copies and destroys a submitted closure on a worker
        where nothing may throw, so the path travels as shared storage. */
    auto want_path = std::make_shared<std::string>(path);

    const bool submitted = api.workers->submit([sink, want_path, digest] {
        /** The worker thread has no caller to unwind into, so nothing it runs
            may escape here; a lost verdict only leaves the path unchecked,
            and the next need re-verifies or downloads the file. */
        cache_check check;

        try {
            check.path = *want_path;

            /** A digest taken now is the only proof the file still carries the
                announced bytes; the length alone proves nothing. */
            try {
                const std::vector<std::uint8_t> bytes =
                    engine::platform::file::read(*want_path);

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
    });

    if (submitted) {
        api.pending.insert(path);
    }

    return false;
}

void resource_store::pump() {
    impl &api = *impl_;
    std::vector<cache_check> done;

    {
        const std::scoped_lock lock(api.sink->mutex);
        done.swap(api.sink->done);
    }

    bool gained = false;

    for (cache_check &check : done) {
        /** A download that finished meanwhile already proved the bytes; its
            verdict replaces anything a check read before the write. */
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

bool resource_store::downloading(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= impl_->entries.size()) {
        return false;
    }

    const resource_entry &entry =
        impl_->entries.at(static_cast<std::size_t>(index));

    return entry.incoming_chunk_count != 0;
}

void resource_store::reset_download(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= impl_->entries.size()) {
        return;
    }

    resource_entry &entry = impl_->entries.at(static_cast<std::size_t>(index));

    entry.incoming.clear();
    entry.incoming.shrink_to_fit();
    entry.incoming_chunks = 0;
    entry.incoming_chunk_count = 0;
    entry.incoming_bytes = 0;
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
        engine::platform::file::make_dir(path.substr(0, slash));
    }

    /* The cache is shared by every window on the machine, so a resource arrives
       through a staging sibling: two instances downloading the same one would
       otherwise interleave their writes into a corrupt cache file. A failure
       leaves whatever valid copy already sits at `path` untouched. */
    try {
        engine::platform::file::write_atomic(path, bytes.data(), bytes.size());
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
}

void resource_store::clear() { impl_->entries.clear(); }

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

bool resource_store::begin_download(int index, std::uint32_t chunk_count,
                                    std::uint32_t total_size) {
    if (index < 0 || chunk_count == 0 || chunk_count > max_resource_chunks ||
        total_size == 0 ||
        static_cast<std::uint64_t>(total_size) > max_resource_bytes ||
        chunk_count != chunk_count_of(total_size)) {
        return false;
    }

    resource_entry *entry = at(static_cast<std::size_t>(index));

    if (entry == nullptr || entry->available) {
        return false;
    }

    entry->incoming.assign(total_size, 0);
    entry->incoming_chunks = 0;
    entry->incoming_bytes = 0;
    entry->incoming_chunk_count = chunk_count;
    return true;
}

bool resource_store::receive_chunk(int index,
                                   const resource_chunk_header &chunk,
                                   std::uint32_t offset,
                                   engine::core::const_byte_span data,
                                   bool *out_completed) {
    if (out_completed != nullptr) {
        *out_completed = false;
    }

    if (index < 0) {
        return false;
    }

    resource_entry *entry = at(static_cast<std::size_t>(index));

    if (entry == nullptr || entry->available || data.empty()) {
        return false;
    }

    if (entry->incoming.empty()) {
        if (!begin_download(index, chunk.chunk_count, chunk.total_size)) {
            return false;
        }

        entry = at(static_cast<std::size_t>(index));
    }

    const std::uint64_t begin =
        static_cast<std::uint64_t>(chunk.chunk_index) * chunk_size;

    const std::uint64_t end = begin + data.size();

    if (entry == nullptr || chunk.chunk_index >= chunk.chunk_count ||
        chunk.chunk_count != entry->incoming_chunk_count ||
        static_cast<std::uint64_t>(offset) != begin ||
        end > entry->incoming.size()) {
        return false;
    }

    SDL_memcpy(std::span<std::uint8_t>{entry->incoming}
                   .subspan(begin, data.size())
                   .data(),
               data.data(), data.size());

    ++entry->incoming_chunks;
    entry->incoming_bytes += static_cast<std::uint32_t>(data.size());

    if (entry->incoming_chunks < entry->incoming_chunk_count) {
        return true;
    }

    const std::string cache_path = store_verified(
        std::as_bytes(std::span(entry->hash)), entry->rel, entry->incoming);

    entry->incoming.clear();
    entry->incoming.shrink_to_fit();
    entry->incoming_chunks = 0;
    entry->incoming_bytes = 0;
    entry->incoming_chunk_count = 0;

    if (cache_path.empty()) {
        return false;
    }

    entry->available = true;
    entry->path = cache_path;

    if (out_completed != nullptr) {
        *out_completed = true;
    }

    return true;
}
} // namespace manotete::game::net
