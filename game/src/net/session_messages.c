#include "manotete/game/net/session_messages.h"

#include <stdlib.h>
#include <string.h>

#include <enet/enet.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_load_owned.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_room.h"

#define MANO_SESSION_MAX_OFFER_BYTES (16U * 1024U * 1024U)
#define MANO_SESSION_UPLOAD_CHUNK_SIZE 16384U

void mano_session_reject_unopened(mano_session_t *session, uint32_t peer_id) {
    if (session == NULL) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    if (ctx == NULL || ctx->server == NULL) {
        return;
    }

    mano_server_state_t *server = (mano_server_state_t *)ctx->server;
    mano_server_data_t *data = mano_server_state_data(server);

    if (data == NULL) {
        return;
    }

    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL) {
        return;
    }

    mano_message_reject_t reject;
    memset(&reject, 0, sizeof(reject));

    mano_net_field_copy(reject.reason, sizeof(reject.reason),
                        "netHostPreparing", 16U);

    (void)mano_server_state_send(server, peer_id, MANO_MSG_REJECT, &reject,
                                 sizeof(reject), true);

    peer->disconnect_at = mano_net_ticks() + MANO_SERVER_KICK_DELAY_MS;
}

void mano_session_pump_upload_request(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    if (ctx->upload_data != NULL &&
        ctx->upload_index < ctx->upload_chunk_count) {
        const size_t offset =
            (size_t)ctx->upload_index * MANO_SESSION_UPLOAD_CHUNK_SIZE;

        const size_t remaining = ctx->upload_data_size > offset
                                     ? ctx->upload_data_size - offset
                                     : 0U;

        const size_t bytes = remaining < MANO_SESSION_UPLOAD_CHUNK_SIZE
                                 ? remaining
                                 : MANO_SESSION_UPLOAD_CHUNK_SIZE;

        size_t packet_size = sizeof(mano_message_resource_part_t) + bytes;
        uint8_t *packet = malloc(packet_size);

        if (packet != NULL) {
            mano_message_resource_part_t *part =
                (mano_message_resource_part_t *)packet;

            memset(part, 0, sizeof(*part));
            memcpy(part->hash, ctx->upload_hash, MANO_HASH_SIZE);
            part->chunk_index = ctx->upload_index;
            part->chunk_count = ctx->upload_chunk_count;
            part->total_size = (uint32_t)ctx->upload_data_size;
            part->bytes = (uint16_t)bytes;
            memcpy(packet + sizeof(*part), ctx->upload_data + offset, bytes);

            (void)mano_session_client_send(session, MANO_MSG_RESOURCE_PART,
                                           packet, packet_size);

            free(packet);
            ++ctx->upload_index;
        }

        return;
    }

    if (!ctx->upload_loading || ctx->upload_done.count == 0U) {
        return;
    }

    const mano_upload_job_t job = ctx->upload_done.items[0];
    MANO_NET_LIST_REMOVE_AT(&ctx->upload_done, 0U);
    ctx->upload_loading = false;

    if (!job.read || job.data == NULL) {
        mano_session_room_set_error(session, "errResourceReadFailed", 21U);
        return;
    }

    if (job.size > MANO_SESSION_MAX_OFFER_BYTES) {
        free(job.data);
        free(job.rel);
        free(job.path);
        return;
    }

    if (mano_net_bytes_equal(job.digest, job.requested, MANO_HASH_SIZE)) {
        free(ctx->upload_data);
        ctx->upload_data = job.data;
        ctx->upload_data_size = job.size;
        ctx->upload_index = 0U;

        ctx->upload_chunk_count =
            (uint32_t)((job.size + MANO_SESSION_UPLOAD_CHUNK_SIZE - 1U) /
                       MANO_SESSION_UPLOAD_CHUNK_SIZE);

        memcpy(ctx->upload_hash, job.requested, MANO_HASH_SIZE);
        free(job.rel);
        free(job.path);
        return;
    }

    // The file changed after it was offered: advertise its current digest
    // instead of sending bytes the catalog will reject.
    (void)mano_session_owned_add(
        session, job.digest, job.size, job.kind, job.owner, job.rel,
        job.rel != NULL ? strlen(job.rel) : 0U, job.path,
        job.path != NULL ? strlen(job.path) : 0U);

    mano_message_upload_offer_t offer;
    memset(&offer, 0, sizeof(offer));
    memcpy(offer.hash, job.digest, MANO_HASH_SIZE);
    offer.size = job.size;
    offer.owner = job.owner;
    offer.kind = job.kind;

    if (job.rel != NULL) {
        mano_net_field_copy(offer.rel, sizeof(offer.rel), job.rel,
                            strlen(job.rel));
    }

    (void)mano_session_client_send(session, MANO_MSG_UPLOAD_OFFER, &offer,
                                   sizeof(offer));

    free(job.data);
    free(job.rel);
    free(job.path);
}

void mano_session_pump_client_events(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    ENetHost *host = (ENetHost *)mano_session_private_client_host(session);

    if (host == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();
    ENetEvent event;

    while (enet_host_service(host, &event, 0U) > 0) {
        switch (event.type) {
        case ENET_EVENT_TYPE_RECEIVE:
            if (event.packet != NULL) {
                const uint32_t type =
                    (uint32_t)(uintptr_t)event.packet->userData;

                mano_session_handle_client_packet(session, 0U, type,
                                                  event.packet->data,
                                                  event.packet->dataLength);

                enet_packet_destroy(event.packet);
            }

            break;

        case ENET_EVENT_TYPE_DISCONNECT: {
            mano_session_context_t *ctx = mano_session_context(session);

            if (ctx != NULL) {
                ctx->client_connected = false;
                (void)mano_net_str_set(&ctx->error, "netDisconnected", 15U);
            }

            break;
        }

        case ENET_EVENT_TYPE_CONNECT:
        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }

    (void)now;
}
