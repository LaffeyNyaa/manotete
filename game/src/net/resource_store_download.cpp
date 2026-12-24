#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/resource_store_state.h"

namespace manotete::game::net {
namespace {
/// The total a started partial reserves from the budget: several parallel
/// transfers of multi-megabyte files would otherwise outrun the disk the same
/// way the old whole-file buffers outran the ram.
constexpr std::uint64_t store_partial_budget_bytes =
    std::uint64_t{96} * 1024 * 1024;
} // namespace

bool resource_store::downloading(int index) const {
    if (index < 0 || static_cast<std::size_t>(index) >= impl_->entries.size()) {
        return false;
    }

    const resource_entry &entry =
        impl_->entries.at(static_cast<std::size_t>(index));

    return entry.incoming_chunk_count != 0;
}

std::optional<std::size_t> resource_store::first_downloading() const {
    for (std::size_t index = 0; index < impl_->entries.size(); ++index) {
        if (impl_->entries.at(index).incoming_chunk_count != 0) {
            return index;
        }
    }

    return std::nullopt;
}

void resource_store::reset_download(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= impl_->entries.size()) {
        return;
    }

    resource_entry &entry = impl_->entries.at(static_cast<std::size_t>(index));

    impl_->drop_partial(
        impl_->cache_path(std::as_bytes(std::span(entry.hash)), entry.rel));

    entry.incoming_chunks = 0;
    entry.incoming_chunk_count = 0;
    entry.incoming_bytes = 0;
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

    resource_state &api = *impl_;

    const std::string path =
        api.cache_path(std::as_bytes(std::span(entry->hash)), entry->rel);

    if (path.empty()) {
        return false;
    }

    const auto held = api.partials.find(path);

    if (held != api.partials.end()) {
        // A row of the same content that is not this one already streams the
        // file; its completion marks every row that shares it. This row
        // retries after that verdict instead of corrupting the half-file.
        if (held->second.owner != index) {
            return false;
        }

        // A restart of this very row: the budget returns before it is
        // claimed again, and the fresh file truncates the old half.
        api.partial_bytes -= held->second.total;

        held->second.stream->close();
        api.partials.erase(held);
    }

    // The announced size is reserved up front, exactly like the server's
    // upload budget, so started transfers can never overrun the disk.
    if (api.partial_bytes + total_size > store_partial_budget_bytes) {
        return false;
    }

    if (const std::size_t slash = path.find_last_of('/');
        slash != std::string::npos) {
        engine::platform::file::file_io::make_dir(path.substr(0, slash));
    }

    const std::string part = path + ".part";

    partial_download partial;
    partial.stream = std::make_unique<std::ofstream>();
    partial.part = part;
    partial.owner = index;
    partial.total = total_size;

    partial.stream->open(engine::platform::file::file_io::native_path(part),
                         static_cast<std::ios_base::openmode>(
                             static_cast<std::uint64_t>(std::ios::binary) |
                             static_cast<std::uint64_t>(std::ios::trunc)));

    if (!partial.stream->is_open()) {
        return false;
    }

    api.partials.emplace(path, std::move(partial));
    api.partial_bytes += total_size;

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

    if (entry->incoming_chunk_count == 0) {
        if (!begin_download(index, chunk.chunk_count, chunk.total_size)) {
            return false;
        }

        entry = at(static_cast<std::size_t>(index));
    }

    resource_state &api = *impl_;

    const std::string path =
        api.cache_path(std::as_bytes(std::span(entry->hash)), entry->rel);

    const auto partial = api.partials.find(path);

    const std::uint64_t begin =
        static_cast<std::uint64_t>(chunk.chunk_index) * chunk_size;

    const std::uint64_t end = begin + data.size();

    // The file is appended to, so a byte that does not open where the transfer
    // stands is a broken transfer, not a reorderable write into a pre-sized
    // buffer: the partial is dropped and the need retried.
    const bool sequential = partial != api.partials.end() &&
                            chunk.chunk_index < chunk.chunk_count &&
                            chunk.chunk_count == entry->incoming_chunk_count &&
                            static_cast<std::uint64_t>(offset) == begin &&
                            end <= partial->second.total &&
                            begin == partial->second.written;

    bool written = false;

    if (sequential) {
        partial->second.stream->write(
            std::bit_cast<const char *>(
                std::bit_cast<std::uintptr_t>(data.data())),
            static_cast<std::streamsize>(data.size()));

        written = static_cast<bool>(*partial->second.stream);

        if (written) {
            partial->second.written = end;
        }
    }

    if (!written) {
        api.drop_partial(path);

        entry->incoming_chunks = 0;
        entry->incoming_chunk_count = 0;
        entry->incoming_bytes = 0;

        engine::core::log_warning(engine::i18n::key::logResourceChunkRejected,
                                  entry->rel);

        return false;
    }

    ++entry->incoming_chunks;
    entry->incoming_bytes += static_cast<std::uint32_t>(data.size());

    if (entry->incoming_chunks < entry->incoming_chunk_count) {
        return true;
    }

    // Whole and on disk: re-hash the `.part` from its own pages, then let the
    // verified rename stand in for the cache file. A cache that already holds
    // this content is never disturbed, because the rename only runs when the
    // streamed bytes match the announced digest.
    partial->second.stream->close();

    bool valid = false;

    try {
        valid =
            engine::core::sha256::sha256_file(path + ".part") == entry->hash;
    } catch (const std::exception &) {
        valid = false;
    }

    const bool landed =
        valid && engine::platform::file::file_io::rename(
                     {.source = path + ".part", .destination = path});

    api.drop_partial(path);

    entry->incoming_chunks = 0;
    entry->incoming_chunk_count = 0;
    entry->incoming_bytes = 0;

    if (!landed) {
        engine::core::log_warning(engine::i18n::key::logResourceChunkRejected,
                                  entry->rel);

        return false;
    }

    note_verified(std::as_bytes(std::span(entry->hash)), entry->rel,
                  static_cast<std::uint32_t>(end));

    // Rows other machines announce the same bytes under share the file, so
    // they take the verdict without waiting for a download of their own.
    for (resource_entry &row : api.entries) {
        if (row.available || api.cache_path(std::as_bytes(std::span(row.hash)),
                                            row.rel) != path) {
            continue;
        }

        row.available = true;
        row.path = path;
    }

    if (out_completed != nullptr) {
        *out_completed = true;
    }

    return true;
}
} // namespace manotete::game::net
