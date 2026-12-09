#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/network/host.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/memory.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"

namespace manotete::game::net {

namespace {

/** One megabyte in the units the memory log reports. */
constexpr std::size_t megabyte = 1024 * 1024;

unsigned long long megabytes_of(std::size_t bytes) {
    return static_cast<unsigned long long>(bytes / megabyte);
}

} // namespace

bool write_resource(server_state &state, server_resource &resource) {
    const engine::core::sha256_digest digest = engine::core::sha256(
        resource.incoming.data(), resource.incoming.size());

    const std::string path =
        state.owner->resources->cache_file(resource.hash.data(), resource.rel);

    if (path.empty() || !hash_equals(resource.hash.data(), digest.data())) {
        return false;
    }

    const std::size_t slash = path.find_last_of('/');

    if (slash != std::string::npos) {
        engine::platform::file::make_dir(path.substr(0, slash));
    }

    if (!engine::platform::file::write(path, resource.incoming.data(),
                                       resource.incoming.size())) {
        engine::platform::file::remove(path);
        return false;
    }

    /** These bytes were hashed just above, so the store may trust the file
        without spending another worker pass on it. */
    state.owner->resources->note_verified(
        resource.hash.data(), resource.rel,
        static_cast<std::uint32_t>(resource.incoming.size()));

    resource.available = true;
    resource.path = path;
    return true;
}

bool transfer_recent_match(const server_sent_transfer &sent,
                           const std::uint8_t hash[hash_size],
                           std::uint64_t now) {
    return hash_equals(sent.hash.data(), hash) &&
           now - sent.ticks < server_need_grace_ms;
}

void server_state::drop_incoming(server_resource &resource) {
    upload_bytes -= std::min(upload_bytes, resource.incoming_accounted);

    resource.incoming_accounted = 0;
    resource.incoming.clear();
    resource.incoming.shrink_to_fit();
    resource.incoming_chunks = 0;
    resource.incoming_chunk_count = 0;
    resource.uploading_peer = 0;
}

void server_state::remember_transfer(server_peer &peer,
                                     const std::uint8_t hash[hash_size],
                                     std::uint64_t now) {
    server_sent_transfer &sent =
        peer.recent_transfers[peer.recent_transfer_cursor];

    std::memcpy(sent.hash.data(), hash, hash_size);
    sent.ticks = now;

    peer.recent_transfer_cursor = static_cast<std::uint8_t>(
        (peer.recent_transfer_cursor + 1) % server_recent_transfer_limit);
}

bool server_state::transfer_recent(const server_peer &peer,
                                   const std::uint8_t hash[hash_size],
                                   std::uint64_t now) const {
    return std::any_of(peer.recent_transfers.begin(),
                       peer.recent_transfers.end(),
                       [hash, now](const server_sent_transfer &sent) {
                           return transfer_recent_match(sent, hash, now);
                       });
}

void server_state::reclaim_resources() {
    const std::size_t before = resources.size();

    std::erase_if(resources, [this](const server_resource &resource) {
        if (resource.uploading_peer != 0 || !resource.incoming.empty()) {
            return false;
        }

        const std::uint8_t *hash = resource.hash.data();

        for (const server_catalog_entry &entry : catalog) {
            if (hash_equals(entry.hash.data(), hash)) {
                return false;
            }
        }

        for (const server_peer &peer : peers) {
            if (hash_equals(peer.pending_hash.data(), hash) ||
                hash_equals(peer.uploading_hash.data(), hash)) {
                return false;
            }

            for (const server_transfer &transfer : peer.transfers) {
                if (hash_equals(transfer.hash.data(), hash)) {
                    return false;
                }
            }
        }

        for (const std::shared_ptr<resource_read> &job : reads_running) {
            if (hash_equals(job->hash.data(), hash)) {
                return false;
            }
        }

        return true;
    });

    /** The erased entries leave their buffers behind unless the vector gives
        the capacity back, which is the memory the prune exists to reclaim. */
    if (resources.size() != before) {
        resources.shrink_to_fit();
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

    if (owner != nullptr && owner->server != nullptr) {
        for (const server_peer &peer : peers) {
            outbound += owner->server->queued_bytes(peer.id);
        }
    }

    engine::core::log_info(
        engine::i18n::key::logServerMemory, megabytes_of(*resident),
        megabytes_of(peak.value_or(*resident)),
        static_cast<unsigned long long>(peers.size()),
        static_cast<unsigned long long>(resources.size()),
        megabytes_of(upload_bytes), megabytes_of(outbound),
        static_cast<unsigned long long>(scripts.size()),
        static_cast<unsigned long long>(script_playback.lines.size()));
}

} // namespace manotete::game::net
