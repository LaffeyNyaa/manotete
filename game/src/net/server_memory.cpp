#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numeric>
#include <optional>
#include <ranges>
#include <span>
#include <string>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/network/host.h"
#include "manotete/engine/platform/memory.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {
/// One megabyte in the units the memory log reports.
constexpr std::size_t megabyte = std::size_t{1024} * 1024;

/// The memory report is the one caller that wants a peer's whole backlog, so it
/// lifts the bound every bulk sender hands the queue walk.
constexpr std::size_t whole_backlog = std::numeric_limits<std::size_t>::max();

unsigned long long megabytes_of(std::size_t bytes) {
    return static_cast<unsigned long long>(bytes / megabyte);
}
} // namespace

bool server_state::write_resource(server_resource &resource) {
    const std::string path = owner()->context().resources->store_verified(
        std::as_bytes(std::span(resource.hash)), resource.rel,
        resource.incoming);

    if (path.empty()) {
        return false;
    }

    resource.available = true;
    resource.path = path;
    return true;
}

bool transfer_recent_match(const server_sent_transfer &sent,
                           engine::core::const_byte_span hash,
                           std::uint64_t now) {
    return hash_equals(std::as_bytes(std::span(sent.hash)), hash) &&
           now - sent.ticks < server_need_grace_ms;
}

void server_state::drop_incoming(server_resource &resource) {
    upload_bytes() -= std::min(upload_bytes(), resource.incoming_accounted);

    resource.incoming_accounted = 0;
    resource.incoming.clear();
    resource.incoming.shrink_to_fit();
    resource.incoming_chunks = 0;
    resource.incoming_chunk_count = 0;
    resource.uploading_peer = 0;
}

void server_state::remember_transfer(server_peer &peer,
                                     engine::core::const_byte_span hash,
                                     std::uint64_t now) {
    server_sent_transfer &sent =
        peer.recent_transfers.at(peer.recent_transfer_cursor);

    hash_store(hash, sent.hash);
    sent.ticks = now;

    peer.recent_transfer_cursor = static_cast<std::uint8_t>(
        (peer.recent_transfer_cursor + 1) % server_recent_transfer_limit);
}

bool server_state::transfer_recent(const server_peer &peer,
                                   engine::core::const_byte_span hash,
                                   std::uint64_t now) {
    return std::ranges::any_of(
        peer.recent_transfers, [hash, now](const server_sent_transfer &sent) {
            return transfer_recent_match(sent, hash, now);
        });
}

namespace {}

bool server_state::hash_unreferenced(engine::core::const_byte_span hash) {
    for (const server_catalog_entry &entry : catalog()) {
        if (hash_equals(std::as_bytes(std::span(entry.hash)), hash)) {
            return false;
        }
    }

    for (const server_peer &peer : peers()) {
        if (hash_equals(std::as_bytes(std::span(peer.pending_hash)), hash) ||
            hash_equals(std::as_bytes(std::span(peer.uploading_hash)), hash)) {
            return false;
        }

        for (const server_transfer &transfer : peer.transfers) {
            if (hash_equals(std::as_bytes(std::span(transfer.hash)), hash)) {
                return false;
            }
        }
    }

    return std::ranges::none_of(reads_running(), [hash](const auto &job) {
        return hash_equals(std::as_bytes(std::span(job->hash)), hash);
    });
} // namespace

void server_state::reclaim_resources() {
    const std::size_t before = resources().size();

    std::erase_if(resources(), [this](const server_resource &resource) {
        if (resource.uploading_peer != 0 || !resource.incoming.empty()) {
            return false;
        }

        return hash_unreferenced(std::as_bytes(std::span(resource.hash)));
    });

    // The erased entries leave their buffers behind unless the vector gives
    // the capacity back, which is the memory the prune exists to reclaim.
    if (resources().size() != before) {
        resources().shrink_to_fit();
        // Rows shifted under the recordings; the catalog shares the tables.
        rebuild_rows();
    }
}

void server_state::log_memory() {
    const std::optional<std::size_t> resident =
        engine::platform::resident_bytes();

    if (!resident.has_value()) {
        return;
    }

    const std::optional<std::size_t> peak =
        engine::platform::peak_resident_bytes();

    std::size_t outbound = 0;

    if (owner() != nullptr && owner()->context().server != nullptr) {
        outbound = std::accumulate(
            peers().begin(), peers().end(), std::size_t{0},
            [this](std::size_t total, const server_peer &peer) {
                return total + owner()->context().server->queued_bytes(
                                   {.peer = peer.id, .cap = whole_backlog});
            });
    }

    engine::core::log_info(
        engine::i18n::key::logServerMemory, megabytes_of(*resident),
        megabytes_of(peak.value_or(*resident)),
        static_cast<unsigned long long>(peers().size()),
        static_cast<unsigned long long>(resources().size()),
        megabytes_of(upload_bytes()), megabytes_of(outbound),
        static_cast<unsigned long long>(scripts().size()),
        static_cast<unsigned long long>(script_playback().lines.size()));
}
} // namespace manotete::game::net
