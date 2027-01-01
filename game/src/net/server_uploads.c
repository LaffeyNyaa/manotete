#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_resources.h"
#include "manotete/game/net/server_state_accessors.h"

static bool mano_upload_still_running(mano_server_state_t *state,
                                      mano_server_peer_t *peer, uint64_t now) {
    mano_server_data_t *data = mano_server_state_data(state);

    mano_server_resource_t *resource =
        mano_server_resource_find(data, peer->uploading_hash);

    const bool referenced =
        mano_server_resource_referenced(data, peer->uploading_hash);

    if (resource == NULL || resource->available || !referenced) {
        peer->uploading = false;
        memset(peer->uploading_hash, 0, sizeof(peer->uploading_hash));
        mano_server_resource_drop_incoming(resource);
        return false;
    }

    if (now - peer->upload_progress_ticks < MANO_SERVER_UPLOAD_TIMEOUT_MS) {
        return true;
    }

    /* A provider that went silent with a partial file loses its reservation
       so another provider can be asked under the same digest. */
    mano_server_resource_drop_incoming(resource);
    peer->uploading = false;
    memset(peer->uploading_hash, 0, sizeof(peer->uploading_hash));
    return false;
}

static mano_status_t mano_request_peer_upload(mano_server_state_t *state,
                                              mano_server_peer_t *peer,
                                              uint64_t now,
                                              bool *waiting_on_other) {
    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->catalog.count; ++index) {
        const mano_server_catalog_entry_t *entry = &data->catalog.items[index];

        if (entry->owner != peer->id && entry->provider != peer->id) {
            continue;
        }

        mano_server_resource_t *resource =
            mano_server_resource_find(data, entry->hash);

        if (resource == NULL || resource->available) {
            continue;
        }

        if (resource->uploading_peer != 0U &&
            resource->uploading_peer != peer->id) {
            *waiting_on_other = true;
            continue;
        }

        if (resource->uploading_peer == 0U &&
            !mano_upload_budget_fits(data->upload_used, entry->size)) {
            *waiting_on_other = true;
            continue;
        }

        mano_message_upload_request_t request;
        memset(&request, 0, sizeof(request));
        memcpy(request.hash, entry->hash, sizeof(request.hash));

        (void)mano_server_packet_enqueue(peer->net_peer,
                                         MANO_MSG_UPLOAD_REQUEST, &request,
                                         sizeof(request), true);

        resource->incoming_accounted = entry->size;
        data->upload_used += entry->size;
        peer->uploading = true;
        memcpy(peer->uploading_hash, entry->hash, MANO_HASH_SIZE);
        peer->upload_ticks = now;
        peer->upload_progress_ticks = now;
        resource->uploading_peer = peer->id;
        return MANO_OK;
    }

    return MANO_ERR_IO;
}

void mano_server_service_uploads(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < data->peers.count; ++index) {
        mano_server_peer_t *peer = &data->peers.items[index];

        if (peer->uploading && mano_upload_still_running(state, peer, now)) {
            continue;
        }

        if (!mano_holds_slot(peer) || !peer->hello || !peer->manifest_done ||
            peer->uploads_complete || peer->uploading) {
            continue;
        }

        bool waiting_on_other = false;

        if (mano_request_peer_upload(state, peer, now, &waiting_on_other) ==
            MANO_OK) {
            continue;
        }

        if (!waiting_on_other) {
            peer->uploads_complete = true;
            const uint32_t empty = 0U;

            (void)mano_server_packet_enqueue(peer->net_peer,
                                             MANO_MSG_UPLOAD_DONE, &empty,
                                             sizeof(empty), true);
        }
    }
}

void mano_server_handle_upload_part(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size) {
    if (state == NULL || data == NULL ||
        size < sizeof(mano_message_resource_part_t)) {
        return;
    }

    mano_server_data_t *server_data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(server_data, peer_id);

    if (peer == NULL || !peer->uploading) {
        return;
    }

    const uint8_t *raw = (const uint8_t *)data;
    mano_message_resource_part_t part;
    memcpy(&part, raw, sizeof(part));

    if (mano_net_hash_equal(part.hash, peer->uploading_hash) != MANO_OK ||
        part.chunk_count == 0U || part.total_size == 0U ||
        part.chunk_index >= part.chunk_count) {
        return;
    }

    const uint64_t expected_chunks =
        ((uint64_t)part.total_size + MANO_CHUNK_SIZE - 1U) / MANO_CHUNK_SIZE;

    const size_t payload = size - sizeof(part);

    if (payload > MANO_CHUNK_SIZE || payload != part.bytes ||
        expected_chunks > MANO_MAX_TRANSFER_CHUNKS ||
        (uint64_t)part.chunk_count != expected_chunks) {
        return;
    }

    mano_server_resource_t *resource =
        mano_server_resource_find(server_data, part.hash);

    if (resource == NULL || resource->available) {
        return;
    }

    const uint64_t offset = (uint64_t)part.chunk_index * MANO_CHUNK_SIZE;

    if (offset + payload > (uint64_t)part.total_size ||
        (uint64_t)part.total_size != resource->incoming_accounted) {
        return;
    }

    if (resource->incoming_count == 0U) {
        if (resource->incoming_capacity < part.total_size) {
            uint8_t *buffer = malloc(part.total_size);

            if (buffer == NULL) {
                return;
            }

            free(resource->incoming);
            resource->incoming = buffer;
            resource->incoming_capacity = part.total_size;
        }

        memset(resource->incoming, 0, part.total_size);
        resource->incoming_count = part.total_size;
        resource->incoming_chunk_count = part.chunk_count;
    }

    if (part.chunk_count != resource->incoming_chunk_count ||
        part.chunk_index != resource->incoming_chunks) {
        return;
    }

    memcpy(resource->incoming + offset, raw + sizeof(part), payload);
    ++resource->incoming_chunks;
    peer->upload_progress_ticks = mano_net_ticks();

    if (resource->incoming_chunks >= resource->incoming_chunk_count) {
        const mano_sha256_digest_t digest =
            mano_sha256_hash(resource->incoming, resource->incoming_count);

        const bool valid = memcmp(digest.bytes, part.hash, MANO_HASH_SIZE) == 0;

        (void)mano_server_packet_enqueue(
            peer->net_peer, MANO_MSG_UPLOAD_DONE, &resource->incoming_chunks,
            sizeof(resource->incoming_chunks), true);

        mano_server_resource_drop_incoming(resource);
        peer->uploading = false;
        memset(peer->uploading_hash, 0, sizeof(peer->uploading_hash));

        if (server_data->upload_used >= part.total_size) {
            server_data->upload_used -= part.total_size;
        }

        if (valid) {
            resource->available = true;
            resource->check_ticks = mano_net_ticks();
        }
    }
}

void mano_server_handle_upload_done(mano_server_state_t *state,
                                    uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer != NULL) {
        peer->manifest_done = true;
        (void)mano_server_accept_try(state);
    }
}

void mano_server_handle_resource_need(mano_server_state_t *state,
                                      uint32_t peer_id,
                                      const uint8_t hash[MANO_HASH_SIZE]) {
    if (state == NULL || hash == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->hello) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < MANO_SERVER_RECENT_TRANSFER_LIMIT;
         ++index) {
        if (mano_transfer_recent_match(&peer->recent_transfers[index], hash,
                                       now)) {
            return;
        }
    }

    const mano_server_resource_t *resource =
        mano_server_resource_by_hash(data, hash);

    if (resource == NULL || !resource->available || resource->size == 0U ||
        resource->path[0] == '\0') {
        return;
    }

    for (size_t index = 0U; index < peer->transfers.count; ++index) {
        if (mano_net_hash_equal(peer->transfers.items[index].hash, hash) ==
            MANO_OK) {
            return;
        }
    }

    MANO_NET_LIST_PUSH(&peer->transfers, (mano_server_transfer_t){0});

    mano_server_transfer_t *transfer =
        &peer->transfers.items[peer->transfers.count - 1U];

    memcpy(transfer->hash, hash, MANO_HASH_SIZE);

    memcpy(transfer->path, resource->path,
           mano_text_length(resource->path, sizeof(transfer->path)));

    transfer->size = resource->size;
    transfer->chunk_count = mano_chunk_count_of(resource->size);
    transfer->index = 0U;
}
