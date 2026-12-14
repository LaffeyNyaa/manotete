#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <span>

#include <SDL3/SDL.h>

#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server.h"

namespace manotete::game::net {
namespace {
/** Decides what an in-flight upload still needs: true when it is healthy and
    the peer must be left alone this frame, false once the claim is cleared. */
bool upload_still_running(server_state &state, server_peer &peer,
                          std::uint64_t now) {
    server_resource *resource =
        state.resource_find(std::as_bytes(std::span(peer.uploading_hash)));

    /** A provider that re-offered its file after the contents changed
        no longer has a catalog entry under the old digest, so the ask
        is answered immediately instead of waiting for the watchdog: the
        client already sent the new offer and its bytes can be requested
        again under the new digest. */
    const bool referenced = std::ranges::any_of(
        state.catalog, [&peer](const server_catalog_entry &entry) {
            return hash_equals(std::as_bytes(std::span(entry.hash)),
                               std::as_bytes(std::span(peer.uploading_hash)));
        });

    if (resource == nullptr || resource->available || !referenced) {
        peer.uploading = false;
        peer.uploading_hash.fill(0);

        if (resource != nullptr) {
            state.drop_incoming(*resource);
        }

        return false;
    }

    if (now - peer.upload_progress_ticks < server_upload_timeout_ms) {
        return true;
    }

    /** The provider went silent with a partial file; dropping it
        lets the retry below, or another provider, ask again. */
    state.drop_incoming(*resource);

    peer.uploading = false;
    peer.uploading_hash.fill(0);

    return false;
}

/** Asks the peer for the first file it owns that the shared budget can still
    carry; reports whether a wait on another provider was seen. */
bool request_peer_upload(server_state &state, server_peer &peer,
                         std::uint64_t now, bool *waiting_on_other) {
    for (const server_catalog_entry &entry : state.catalog) {
        if (entry.owner != peer.id && entry.provider != peer.id) {
            continue;
        }

        server_resource *resource =
            state.resource_find(std::as_bytes(std::span(entry.hash)));

        if (resource == nullptr || resource->available) {
            continue;
        }

        if (resource->uploading_peer != 0 &&
            resource->uploading_peer != peer.id) {
            *waiting_on_other = true;
            continue;
        }

        /** One provider's partial file takes its whole part of the shared
            budget up front, so an upload never starts that cannot fit. */
        if (resource->uploading_peer == 0 &&
            !upload_budget_fits(state.upload_bytes, entry.size)) {
            *waiting_on_other = true;
            continue;
        }

        message_upload_request request{};
        std::memcpy(request.hash.data(), entry.hash.data(), hash_size);
        state.send(peer.id, msg::UploadRequest, &request, sizeof(request));

        /** Asking for the file reserves its whole buffer now, so a second
            provider asked in the same frame cannot take the budget these
            bytes need before the first chunk arrives. */
        resource->incoming_accounted = entry.size;

        state.upload_bytes += entry.size;
        peer.uploading = true;
        peer.uploading_hash = entry.hash;
        peer.upload_ticks = now;
        peer.upload_progress_ticks = now;
        resource->uploading_peer = peer.id;

        return true;
    }

    return false;
}
} // namespace

void server_state::service_uploads() {
    const std::uint64_t now = SDL_GetTicks();

    for (server_peer &peer : peers) {
        if (peer.uploading && upload_still_running(*this, peer, now)) {
            continue;
        }

        if (!holds_slot(peer) || !peer.hello || !peer.manifest_done ||
            peer.uploads_complete || peer.uploading) {
            continue;
        }

        bool waiting_on_other = false;

        if (request_peer_upload(*this, peer, now, &waiting_on_other)) {
            continue;
        }

        /** A file another provider is already sending is not missing work: the
            provider simply has nothing to do until that transfer lands. */
        if (!waiting_on_other) {
            peer.uploads_complete = true;
            const std::uint32_t empty = 0;
            send(peer.id, msg::UploadDone, &empty, sizeof(empty));
        }
    }
}

void server_state::handle_upload_part(server_peer &peer,
                                      const message_resource_part &part,
                                      std::size_t size) {
    if (!peer.uploading ||
        !hash_equals(std::as_bytes(std::span(peer.uploading_hash)),
                     std::as_bytes(std::span(part.hash))) ||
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

    server_resource *resource =
        resource_find(std::as_bytes(std::span(part.hash)));

    if (resource == nullptr || resource->available) {
        return;
    }

    /** A part must match the catalogued length; otherwise a provider could
        charge an arbitrary buffer to the room's upload budget. */
    const server_catalog_entry *entry = nullptr;

    for (const server_catalog_entry &candidate : catalog) {
        if (hash_equals(std::as_bytes(std::span(candidate.hash)),
                        std::as_bytes(std::span(part.hash)))) {
            entry = &candidate;
            break;
        }
    }

    if (entry == nullptr || entry->size != part.total_size) {
        return;
    }

    if (resource->incoming.empty()) {
        /** The request that asked for this file already reserved its buffer;
            a part arriving without that reservation has no budget slot. */
        if (resource->incoming_accounted != part.total_size) {
            return;
        }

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

    const std::span<const std::uint8_t, std::dynamic_extent> raw{
        std::bit_cast<const std::uint8_t *>(
            std::bit_cast<std::uintptr_t>(&part) + sizeof(part)),
        payload};

    const std::span<std::uint8_t> room{resource->incoming};

    std::memcpy(room.subspan(offset, payload).data(), raw.data(), payload);
    ++resource->incoming_chunks;
    peer.upload_progress_ticks = SDL_GetTicks();

    if (resource->incoming_chunks < resource->incoming_chunk_count) {
        return;
    }

    const bool written = write_resource(*this, *resource);

    drop_incoming(*resource);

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
        server_resource *resource =
            resource_find(std::as_bytes(std::span(peer.uploading_hash)));

        /** A provider acknowledges a file right after its last chunk, so this
            notice can arrive once the room already asked for the next file.
            That request has received no chunk yet and must not be cancelled by
            the acknowledgement of the file before it. */
        const bool acknowledges_previous_file = resource != nullptr &&
                                                !resource->available &&
                                                resource->incoming_chunks == 0;

        if (!acknowledges_previous_file) {
            bool written = false;

            if (resource != nullptr && !resource->available &&
                !resource->incoming.empty()) {
                written = write_resource(*this, *resource);
            }

            if (resource != nullptr) {
                drop_incoming(*resource);
            }

            peer.uploading = false;
            peer.uploading_hash.fill(0);

            if (written) {
                announce_available(*resource);
            }
        }
    }

    service_uploads();
    try_accept(*this);
}
} // namespace manotete::game::net
