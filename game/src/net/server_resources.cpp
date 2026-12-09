#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/local_offer.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_internal.h"

namespace manotete::game::net {
namespace {

/** How often one client's repeated request for a resource the room does not
    hold yet may reach the log; the request itself is repeated every frame until
    the transfer starts, so the warning must not follow that cadence. */
constexpr std::uint64_t need_warn_interval_ms = 5000;

/** Reports a cache file the room can no longer read; the requesting client
    retries the transfer, so one line per interval says the same thing. */
void warn_read_failed(server_state &state, const std::string &path) {
    const std::uint64_t now = SDL_GetTicks();

    if (now - state.read_warn_ticks < need_warn_interval_ms) {
        return;
    }

    state.read_warn_ticks = now;

    engine::core::log_warning(engine::i18n::key::logResourceReadFailed,
                              path.c_str());
}

/** Replaces the digest a changed file was catalogued under with the digest of
    its new bytes, so the room keeps addressing the resource by content and no
    peer ever receives bytes that no longer match what it asked for. */
void republish_resource(server_state &state, const resource_read &job) {
    const std::uint32_t size = job.size;

    std::size_t updated = 0;

    for (server_catalog_entry &entry : state.catalog) {
        if (!hash_equals(entry.hash.data(), job.hash.data())) {
            continue;
        }

        entry.hash = job.actual;
        entry.size = size;
        ++updated;

        const server_resource *resource =
            state.resource_find(entry.hash.data());

        message_catalog_entry message{};
        std::memcpy(message.hash, entry.hash.data(), hash_size);
        message.size = entry.size;
        message.owner = entry.owner;
        message.kind = entry.kind;

        message.available = resource != nullptr && resource->available ? 1 : 0;

        wire_copy(message.rel, sizeof(message.rel), entry.rel);
        state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);
    }

    /** Another answer already republished this file, so nothing is left to
        correct and the warning stays one line. */
    if (updated == 0) {
        return;
    }

    engine::core::log_warning(engine::i18n::key::logResourceChanged,
                              job.rel.c_str());

    /** A peer still receiving the old digest, or still providing it, is dropped
        back to the corrected catalog instead of finishing bytes the room can no
        longer address. */
    for (server_peer &peer : state.peers) {
        std::erase_if(peer.transfers, [&job](const server_transfer &transfer) {
            return hash_equals(transfer.hash.data(), job.hash.data());
        });

        if (peer.uploading &&
            hash_equals(peer.uploading_hash.data(), job.hash.data())) {
            peer.uploading = false;
            peer.uploading_hash.fill(0);
        }

        if (hash_equals(peer.pending_hash.data(), job.hash.data())) {
            peer.pending_hash.fill(0);
        }
    }

    if (server_resource *stale = state.resource_find(job.hash.data());
        stale != nullptr) {
        stale->available = false;
        stale->path.clear();
        state.drop_incoming(*stale);
        stale->announced = false;
    }

    if (server_resource *fresh =
            state.resource_ensure(job.actual.data(), size, job.rel);
        fresh != nullptr) {
        fresh->available = true;
        fresh->path = job.path;

        state.announce_available(*fresh);
    }
}

} // namespace

server_catalog_entry *
server_state::catalog_add(const message_upload_offer &offer) {
    const std::string_view rel = wire_text(offer.rel, rel_capacity);

    if (rel.empty()) {
        return nullptr;
    }

    for (server_catalog_entry &entry : catalog) {
        if (entry.owner == offer.owner && entry.rel == rel) {
            std::memcpy(entry.hash.data(), offer.hash, hash_size);
            entry.size = offer.size;
            entry.kind = offer.kind;
            return &entry;
        }
    }

    server_catalog_entry entry;
    std::memcpy(entry.hash.data(), offer.hash, hash_size);
    entry.size = offer.size;
    entry.owner = offer.owner;
    entry.kind = offer.kind;
    entry.rel = std::string(rel);
    catalog.push_back(std::move(entry));
    return &catalog.back();
}

server_resource *
server_state::resource_find(const std::uint8_t hash[hash_size]) {
    for (server_resource &resource : resources) {
        if (hash_equals(resource.hash.data(), hash)) {
            return &resource;
        }
    }

    return nullptr;
}

const server_resource *
server_state::resource_find(const std::uint8_t hash[hash_size]) const {
    for (const server_resource &resource : resources) {
        if (hash_equals(resource.hash.data(), hash)) {
            return &resource;
        }
    }

    return nullptr;
}

server_resource *
server_state::resource_ensure(const std::uint8_t hash[hash_size],
                              std::uint32_t size, std::string_view rel) {
    if (server_resource *existing = resource_find(hash)) {
        return existing;
    }

    server_resource resource;
    std::memcpy(resource.hash.data(), hash, hash_size);
    resource.size = size;
    resource.rel = std::string(rel);

    const std::string path = owner->resources->cache_file(hash, resource.rel);

    if (owner->resources->cache_hit(hash, resource.rel, size)) {
        resource.available = true;
        resource.path = path;
    }

    resources.push_back(std::move(resource));
    return &resources.back();
}

void server_state::announce_available(server_resource &resource) {
    if (resource.announced) {
        return;
    }

    resource.announced = true;

    message_resource_ready message{};
    std::memcpy(message.hash, resource.hash.data(), hash_size);

    broadcast(msg::ResourceReady, &message, sizeof(message), false);
}

void server_state::send_catalog(std::uint32_t peer_id) {
    for (const server_catalog_entry &entry : catalog) {
        const server_resource *resource = resource_find(entry.hash.data());

        message_catalog_entry message{};
        std::memcpy(message.hash, entry.hash.data(), hash_size);
        message.size = entry.size;
        message.owner = entry.owner;
        message.kind = entry.kind;

        message.available = resource != nullptr && resource->available ? 1 : 0;

        wire_copy(message.rel, sizeof(message.rel), entry.rel);
        send(peer_id, msg::CatalogEntry, &message, sizeof(message));
    }

    message_catalog_end end{};
    end.count = static_cast<std::uint32_t>(catalog.size());
    send(peer_id, msg::CatalogEnd, &end, sizeof(end));
}

void server_state::handle_resource_need(server_peer &peer,
                                        const message_resource_need &need) {
    if (!peer.hello) {
        return;
    }

    server_resource *resource = resource_find(need.hash);

    if (resource == nullptr) {
        return;
    }

    for (const server_transfer &transfer : peer.transfers) {
        if (hash_equals(transfer.hash.data(), need.hash)) {
            return;
        }
    }

    if (peer.transfers.size() >= max_parallel_transfers) {
        return;
    }

    const std::uint64_t now = SDL_GetTicks();

    /** The client repeats its need every frame until the first chunk arrives,
        so the transfer just queued must not be queued again meanwhile. */
    if (transfer_recent(peer, need.hash, now)) {
        return;
    }

    if (!resource->available) {
        if (now - need_warn_ticks >= need_warn_interval_ms) {
            need_warn_ticks = now;

            engine::core::log_warning(
                engine::i18n::key::logResourceNeedUnserved,
                static_cast<unsigned long long>(peer.id),
                resource->rel.c_str());
        }

        return;
    }

    if (reads_running.size() >= server_reads_in_flight_limit) {
        return;
    }

    std::array<std::uint8_t, hash_size> hash{};
    std::memcpy(hash.data(), need.hash, hash_size);

    std::size_t peer_reads = 0;

    for (const std::shared_ptr<resource_read> &pending : reads_running) {
        if (pending->peer != peer.id) {
            continue;
        }

        if (pending->hash == hash) {
            return;
        }

        ++peer_reads;
    }

    if (peer_reads >= server_reads_per_peer_limit) {
        return;
    }

    auto job = std::make_shared<resource_read>();
    job->peer = peer.id;
    job->hash = hash;
    job->rel = resource->rel;
    job->path = resource->path;

    auto *state = this;
    const std::string path = resource->path;

    if (!owner->hashes->submit([state, job, path]() {
            try {
                const std::optional<std::size_t> size =
                    engine::platform::file::size(path);

                if (size.has_value() && *size <= max_offer_bytes) {
                    job->size = static_cast<std::uint32_t>(*size);

                    /** The file is re-hashed off the frame loop: bytes that
                        changed after the catalog was built must never reach
                        the room. */
                    const engine::core::sha256_digest digest =
                        engine::core::sha256_file(path);

                    std::memcpy(job->actual.data(), digest.data(), hash_size);

                    job->matched =
                        hash_equals(job->actual.data(), job->hash.data());
                }
            } catch (const std::exception &) {
                job->size = 0;
                job->matched = false;
            }

            const std::lock_guard<std::mutex> lock(state->reads_mutex);
            state->reads_done.push_back(job);
        })) {

        return;
    }

    peer.pending_hash = hash;
    reads_running.push_back(std::move(job));
}

void server_state::collect_reads() {
    std::vector<std::shared_ptr<resource_read>> done;

    {
        const std::lock_guard<std::mutex> lock(reads_mutex);
        done.swap(reads_done);
    }

    for (const std::shared_ptr<resource_read> &job : done) {
        for (std::size_t index = reads_running.size(); index-- > 0;) {
            if (reads_running[index] == job) {
                reads_running.erase(reads_running.begin() +
                                    static_cast<std::ptrdiff_t>(index));

                break;
            }
        }

        server_peer *peer = nullptr;

        for (server_peer &candidate : peers) {
            if (candidate.id == job->peer) {
                peer = &candidate;
                break;
            }
        }

        /** The read is over, so the marker no longer means the peer waits for
            anything; leaving it set would pin the resource in the prune. */
        if (peer != nullptr &&
            hash_equals(peer->pending_hash.data(), job->hash.data())) {
            peer->pending_hash.fill(0);
        }

        /** The file changed after it was catalogued: the room is corrected
            instead of receiving bytes that no longer match its digest. */
        if (!job->matched) {
            if (job->size != 0 && job->size <= max_offer_bytes) {
                republish_resource(*this, *job);
            } else {
                warn_read_failed(*this, job->path);
            }

            continue;
        }

        if (peer == nullptr || !peer->hello ||
            peer->transfers.size() >= max_parallel_transfers) {
            continue;
        }

        server_resource *resource = resource_find(job->hash.data());

        if (resource == nullptr || !resource->available) {
            continue;
        }

        const std::uint32_t size = job->size;

        const std::uint32_t chunks = chunk_count_of(size);

        if (chunks == 0 || chunks > max_transfer_chunks) {
            continue;
        }

        bool duplicate = false;

        for (const server_transfer &transfer : peer->transfers) {
            if (hash_equals(transfer.hash.data(), job->hash.data())) {
                duplicate = true;
                break;
            }
        }

        if (duplicate) {
            continue;
        }

        server_transfer transfer;
        transfer.hash = job->hash;
        transfer.path = job->path;
        transfer.size = size;
        transfer.chunk_count = chunks;

        peer->transfers.push_back(std::move(transfer));
    }
}

void server_state::update_downloads() {
    alignas(message_resource_part)
        std::uint8_t buffer[sizeof(message_resource_part) + chunk_size];

    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : peers) {
        if (peer.transfers.empty()) {
            continue;
        }

        /** A peer still draining the chunks already queued gets nothing new
            this frame; queueing ahead of the drain only grows ENet's buffers.
         */
        if (owner != nullptr && owner->server != nullptr &&
            owner->server->queued_bytes(peer.id) >= server_send_window_bytes) {
            continue;
        }

        std::uint32_t sent = 0;

        while (sent < server_chunks_per_frame) {
            bool progress = false;

            for (server_transfer &transfer : peer.transfers) {
                if (sent >= server_chunks_per_frame) {
                    break;
                }

                if (transfer.index >= transfer.chunk_count) {
                    continue;
                }

                const std::uint32_t offset =
                    transfer.index * static_cast<std::uint32_t>(chunk_size);

                const std::uint32_t bytes = std::min<std::uint32_t>(
                    static_cast<std::uint32_t>(chunk_size),
                    transfer.size - offset);

                auto *part = reinterpret_cast<message_resource_part *>(buffer);
                std::memset(part, 0, sizeof(*part));
                std::memcpy(part->hash, transfer.hash.data(), hash_size);
                part->chunk_index = transfer.index;
                part->chunk_count = transfer.chunk_count;
                part->total_size = transfer.size;
                part->bytes = static_cast<std::uint16_t>(bytes);

                if (!engine::platform::file::read_range(
                        transfer.path, offset,
                        buffer + sizeof(message_resource_part), bytes)) {
                    /** The cached file cannot serve this chunk any more, so
                        the transfer ends here; the client asks again and the
                        next read re-verifies the file. */
                    warn_read_failed(*this, transfer.path);

                    transfer.index = transfer.chunk_count;
                    continue;
                }

                send_bulk(peer.id, msg::ResourcePart, buffer,
                          sizeof(message_resource_part) + bytes);

                ++transfer.index;
                ++sent;
                progress = true;
            }

            if (!progress) {
                break;
            }
        }

        /** Finished transfers are remembered before they are erased, so the
            peer's repeated need does not restart a file it just received. */
        for (std::size_t index = peer.transfers.size(); index-- > 0;) {
            const server_transfer &transfer = peer.transfers[index];

            if (transfer.index < transfer.chunk_count) {
                continue;
            }

            remember_transfer(peer, transfer.hash.data(), now);

            peer.transfers.erase(peer.transfers.begin() +
                                 static_cast<std::ptrdiff_t>(index));
        }
    }
}

namespace server_detail {

void handle_offer(server_state &state, server_peer &peer,
                  const message_upload_offer &offer) {
    if (!peer.hello || wire_text(offer.rel, sizeof(offer.rel)).empty()) {
        return;
    }

    message_upload_offer normalized = offer;

    const std::uint32_t self_owner =
        peer.info.resource_owner != 0 ? peer.info.resource_owner : peer.id;

    const bool is_character =
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterJson) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterSprite) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterVoice) ||
        normalized.kind ==
            static_cast<std::uint8_t>(resource_kind::CharacterPresetVoice);

    if (is_character) {
        if (state.host_characters) {
            if (peer.id != state.owner->self_id) {
                return;
            }

            normalized.owner = 0;
        } else {
            normalized.owner = self_owner;
        }
    } else if (normalized.owner != 0) {
        return;
    }

    server_catalog_entry *entry = state.catalog_add(normalized);

    if (entry == nullptr) {
        return;
    }

    entry->provider = peer.id;

    state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (peer.uploads_complete) {
        peer.uploads_complete = false;
    }

    const server_resource *resource = state.resource_find(entry->hash.data());

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource != nullptr && resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);
}

} // namespace server_detail

bool register_local_offer(session &session_data, server_state &state,
                          resource_kind kind, const std::string &rel,
                          const std::string &path, std::uint32_t size,
                          const std::array<std::uint8_t, hash_size> &digest,
                          bool owned) {
    message_upload_offer offer{};
    std::copy(digest.begin(), digest.end(), offer.hash);
    offer.size = size;
    offer.owner = 0;
    offer.kind = static_cast<std::uint8_t>(kind);
    wire_copy(offer.rel, sizeof(offer.rel), rel);

    server_catalog_entry *entry = state.catalog_add(offer);

    if (entry == nullptr) {
        return false;
    }

    entry->provider = 0;

    server_resource *resource =
        state.resource_ensure(entry->hash.data(), entry->size, entry->rel);

    if (resource == nullptr) {
        return false;
    }

    resource->available = true;
    resource->path = path;

    if (owned) {
        owned_add(session_data, digest.data(), rel.c_str(), path.c_str(),
                  static_cast<std::uint8_t>(kind), 0);
    }

    message_catalog_entry message{};
    std::memcpy(message.hash, entry->hash.data(), hash_size);
    message.size = entry->size;
    message.owner = entry->owner;
    message.kind = entry->kind;
    message.available = resource->available ? 1 : 0;
    wire_copy(message.rel, sizeof(message.rel), entry->rel);
    state.broadcast(msg::CatalogEntry, &message, sizeof(message), false);

    return true;
}

bool publish_local_file(session &session_data, server_state &state,
                        resource_kind kind, const std::string &rel,
                        bool owned) {
    const std::string path = session_data.game->data->path(rel);
    const std::optional<std::size_t> size = engine::platform::file::size(path);

    if (!size || *size == 0 ||
        static_cast<std::uint64_t>(*size) > max_offer_bytes) {
        return false;
    }

    engine::core::sha256_digest digest;

    try {
        digest = engine::core::sha256_file(path);
    } catch (const std::exception &) {
        return false;
    }

    return register_local_offer(session_data, state, kind, rel, path,
                                static_cast<std::uint32_t>(*size), digest,
                                owned);
}

} // namespace manotete::game::net
