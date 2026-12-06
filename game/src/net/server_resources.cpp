#include "mano/game/net/server.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/net/resource_store.h"
#include "mano/game/net/server_internal.h"

namespace mano::game::net {
namespace {

/** How often one client's repeated request for a resource the room does not
    hold yet may reach the log; the request itself is repeated every frame until
    the transfer starts, so the warning must not follow that cadence. */
constexpr std::uint64_t need_warn_interval_ms = 5000;

std::uint32_t chunk_count_of(std::uint32_t total_size) {
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(total_size) + chunk_size - 1) / chunk_size);
}

/** Writes a fully downloaded resource into the local cache. */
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

/** Replaces the digest a changed file was catalogued under with the digest of
    its new bytes, so the room keeps addressing the resource by content and no
    peer ever receives bytes that no longer match what it asked for. */
void republish_resource(server_state &state, const resource_read &job) {
    const std::uint32_t size = static_cast<std::uint32_t>(job.data->size());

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
        stale->incoming.clear();
        stale->incoming_chunks = 0;
        stale->incoming_chunk_count = 0;
        stale->uploading_peer = 0;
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

void server_state::service_uploads() {
    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : peers) {
        if (peer.uploading) {
            server_resource *resource =
                resource_find(peer.uploading_hash.data());

            /** A provider that re-offered its file after the contents changed
                no longer has a catalog entry under the old digest, so the ask
                is answered immediately instead of waiting for the watchdog: the
                client already sent the new offer and its bytes can be requested
                again under the new digest. */
            bool referenced = false;

            for (const server_catalog_entry &entry : catalog) {
                if (hash_equals(entry.hash.data(),
                                peer.uploading_hash.data())) {
                    referenced = true;
                    break;
                }
            }

            if (resource == nullptr || resource->available || !referenced) {
                peer.uploading = false;
                peer.uploading_hash.fill(0);

                if (resource != nullptr) {
                    resource->uploading_peer = 0;
                }
            } else if (now - peer.upload_progress_ticks <
                       server_upload_timeout_ms) {
                continue;
            } else {
                /** The provider went silent with a partial file; dropping it
                    lets the retry below, or another provider, ask again. */
                resource->incoming.clear();

                resource->incoming_chunks = 0;
                resource->incoming_chunk_count = 0;
                resource->uploading_peer = 0;
                peer.uploading = false;
                peer.uploading_hash.fill(0);
            }
        }

        if (!holds_slot(peer) || !peer.hello || !peer.manifest_done ||
            peer.uploads_complete || peer.uploading) {
            continue;
        }

        bool waiting_on_other = false;
        bool requested = false;

        for (const server_catalog_entry &entry : catalog) {
            if (entry.owner != peer.id && entry.provider != peer.id) {
                continue;
            }

            server_resource *resource = resource_find(entry.hash.data());

            if (resource == nullptr || resource->available) {
                continue;
            }

            if (resource->uploading_peer != 0 &&
                resource->uploading_peer != peer.id) {
                waiting_on_other = true;
                continue;
            }

            message_upload_request request{};
            std::memcpy(request.hash, entry.hash.data(), hash_size);
            send(peer.id, msg::UploadRequest, &request, sizeof(request));

            peer.uploading = true;
            peer.uploading_hash = entry.hash;
            peer.upload_ticks = now;
            peer.upload_progress_ticks = now;
            resource->uploading_peer = peer.id;
            requested = true;
            break;
        }

        /** A file another provider is already sending is not missing work: the
            provider simply has nothing to do until that transfer lands. */
        if (!requested && !waiting_on_other) {
            peer.uploads_complete = true;

            const std::uint32_t empty = 0;
            send(peer.id, msg::UploadDone, &empty, sizeof(empty));
        }
    }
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

void server_state::handle_upload_part(server_peer &peer,
                                      const message_resource_part &part,
                                      std::size_t size) {
    if (!peer.uploading ||
        !hash_equals(peer.uploading_hash.data(), part.hash) ||
        part.chunk_count == 0 || part.total_size == 0) {
        return;
    }

    const std::uint64_t payload = size - sizeof(part);

    const std::uint64_t expected_chunks =
        (static_cast<std::uint64_t>(part.total_size) + chunk_size - 1) /
        chunk_size;

    if (payload > chunk_size || payload != part.bytes ||
        part.chunk_index >= part.chunk_count ||
        expected_chunks > max_transfer_chunks ||
        part.chunk_count != static_cast<std::uint32_t>(expected_chunks)) {
        return;
    }

    server_resource *resource = resource_find(part.hash);

    if (resource == nullptr || resource->available) {
        return;
    }

    if (resource->incoming.empty()) {
        resource->incoming.assign(part.total_size, 0);
        resource->incoming_chunks = 0;
        resource->incoming_chunk_count = part.chunk_count;
        resource->size = part.total_size;
    }

    if (part.chunk_count != resource->incoming_chunk_count) {
        return;
    }

    const std::uint64_t offset =
        static_cast<std::uint64_t>(part.chunk_index) * chunk_size;

    if (offset + payload > resource->incoming.size()) {
        return;
    }

    const auto *bytes = reinterpret_cast<const std::uint8_t *>(&part + 1);
    std::memcpy(resource->incoming.data() + offset, bytes, payload);
    ++resource->incoming_chunks;
    peer.upload_progress_ticks = SDL_GetTicks();

    if (resource->incoming_chunks < resource->incoming_chunk_count) {
        return;
    }

    const bool written = write_resource(*this, *resource);

    resource->incoming.clear();
    resource->incoming.shrink_to_fit();
    resource->incoming_chunks = 0;
    resource->incoming_chunk_count = 0;
    resource->uploading_peer = 0;

    peer.uploading = false;
    peer.uploading_hash.fill(0);

    if (written) {
        announce_available(*resource);
    }

    /** The provider is free again, so the next file starts now instead of
        waiting for the next frame. */
    service_uploads();
}

void server_state::handle_upload_done(server_peer &peer) {
    if (peer.uploading) {
        server_resource *resource = resource_find(peer.uploading_hash.data());

        /** A provider acknowledges a file right after its last chunk, so this
            notice can arrive once the room already asked for the next file.
            That request has received no chunk yet and must not be cancelled by
            the acknowledgement of the file before it. */
        const bool acknowledges_previous_file = resource != nullptr &&
                                                !resource->available &&
                                                resource->incoming_chunks == 0;

        if (!acknowledges_previous_file) {
            if (resource != nullptr && !resource->available &&
                !resource->incoming.empty()) {
                const bool written = write_resource(*this, *resource);

                resource->incoming.clear();
                resource->incoming.shrink_to_fit();
                resource->incoming_chunks = 0;
                resource->incoming_chunk_count = 0;

                if (written) {
                    announce_available(*resource);
                }
            }

            if (resource != nullptr) {
                resource->uploading_peer = 0;
            }

            peer.uploading = false;
            peer.uploading_hash.fill(0);
        }
    }

    service_uploads();
    try_accept(*this);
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

    if (!resource->available) {
        const std::uint64_t now = SDL_GetTicks();

        if (now - need_warn_ticks >= need_warn_interval_ms) {
            need_warn_ticks = now;

            engine::core::log_warning(
                engine::i18n::key::logResourceNeedUnserved,
                static_cast<unsigned long long>(peer.id),
                resource->rel.c_str());
        }

        return;
    }

    std::array<std::uint8_t, hash_size> hash{};
    std::memcpy(hash.data(), need.hash, hash_size);
    peer.pending_hash = hash;

    for (const std::shared_ptr<resource_read> &pending : reads_running) {
        if (pending->peer == peer.id && pending->hash == hash) {
            return;
        }
    }

    auto job = std::make_shared<resource_read>();
    job->peer = peer.id;
    job->hash = hash;
    job->rel = resource->rel;
    job->path = resource->path;
    job->data = std::make_shared<std::vector<std::uint8_t>>();

    auto *state = this;
    const std::string path = resource->path;

    if (!owner->hashes->submit([state, job, path]() {
            try {
                *job->data = engine::platform::file::read(path);
            } catch (const std::exception &) {
                job->data->clear();
            }

            /** The file is re-hashed off the frame loop: bytes that changed
                after the catalog was built must never reach the room. */
            if (!job->data->empty()) {
                const engine::core::sha256_digest digest =
                    engine::core::sha256(job->data->data(), job->data->size());

                std::memcpy(job->actual.data(), digest.data(), hash_size);

                job->matched =
                    hash_equals(job->actual.data(), job->hash.data());
            }

            const std::lock_guard<std::mutex> lock(state->reads_mutex);
            state->reads_done.push_back(job);
        })) {

        return;
    }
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

        /** The file changed after it was catalogued: the room is corrected
            instead of receiving bytes that no longer match its digest. */
        if (!job->matched) {
            if (!job->data->empty() && job->data->size() <= max_offer_bytes) {
                republish_resource(*this, *job);
            }

            continue;
        }

        server_peer *peer = nullptr;

        for (server_peer &candidate : peers) {
            if (candidate.id == job->peer) {
                peer = &candidate;
                break;
            }
        }

        if (peer == nullptr || !peer->hello ||
            peer->transfers.size() >= max_parallel_transfers ||
            job->data->empty() || job->data->size() > UINT32_MAX) {
            continue;
        }

        server_resource *resource = resource_find(job->hash.data());

        if (resource == nullptr || !resource->available) {
            continue;
        }

        const std::uint32_t size =
            static_cast<std::uint32_t>(job->data->size());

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
        transfer.data = std::move(*job->data);
        transfer.size = size;
        transfer.chunk_count = chunks;

        peer->transfers.push_back(std::move(transfer));
    }
}

void server_state::update_downloads() {
    alignas(message_resource_part)
        std::uint8_t buffer[sizeof(message_resource_part) + chunk_size];

    for (server_peer &peer : peers) {
        if (peer.transfers.empty()) {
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

                std::memcpy(buffer + sizeof(message_resource_part),
                            transfer.data.data() + offset, bytes);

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

        std::erase_if(peer.transfers, [](const server_transfer &transfer) {
            return transfer.index >= transfer.chunk_count;
        });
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

} // namespace mano::game::net
