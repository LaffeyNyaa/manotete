#include "manotete/game/net/server_resources_downloads.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_core_types.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_resources.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_server_update_downloads(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_byte_list_t *buffer = mano_server_packet_download_buffer(state);

    if (data == NULL || buffer == NULL) {
        return;
    }

    size_t chunks = 0U;

    /* Stream at most a bounded number of chunks per frame across all peers;
       a peer whose outbound backlog exceeds the snapshot threshold is skipped
       so one stalled socket cannot pin the room's resident memory. */
    for (size_t p = 0U;
         p < data->peers.count && chunks < MANO_SERVER_CHUNKS_PER_FRAME; ++p) {
        mano_server_peer_t *peer = &data->peers.items[p];

        if (peer->net_peer == NULL || !peer->hello ||
            peer->transfers.count == 0U) {
            continue;
        }

        if (peer->disconnect_at != 0ULL) {
            MANO_NET_LIST_RESET(&peer->transfers);
            continue;
        }

        size_t index = 0U;

        while (index < peer->transfers.count &&
               chunks < MANO_SERVER_CHUNKS_PER_FRAME) {
            mano_server_transfer_t *transfer = &peer->transfers.items[index];
            const uint32_t chunk_index = transfer->index;

            if (chunk_index >= transfer->chunk_count ||
                transfer->size > MANO_MAX_OFFER_BYTES) {
                MANO_NET_LIST_REMOVE_AT(&peer->transfers, index);
                continue;
            }

            uint64_t file_size = 0ULL;

            if (mano_file_io_size(transfer->path, strlen(transfer->path),
                                  &file_size) != MANO_OK ||
                file_size != (uint64_t)transfer->size) {
                MANO_NET_LIST_REMOVE_AT(&peer->transfers, index);
                continue;
            }

            mano_bytes_result_t file = mano_file_io_read_prefix(
                transfer->path, strlen(transfer->path), (size_t)file_size);

            if (file.status != MANO_OK || file.data == NULL) {
                MANO_NET_LIST_REMOVE_AT(&peer->transfers, index);
                continue;
            }

            const size_t offset = (size_t)chunk_index * MANO_CHUNK_SIZE;

            const size_t remaining =
                file.size > offset ? file.size - offset : 0U;

            const size_t payload =
                remaining < MANO_CHUNK_SIZE ? remaining : MANO_CHUNK_SIZE;

            buffer->count = 0U;

            const mano_resource_chunk_header_t header = {
                .chunk_index = chunk_index,
                .chunk_count = transfer->chunk_count,
                .total_size = transfer->size,
            };

            const bool fits = mano_byte_list_reserve(
                                  buffer, sizeof(header) + payload) == MANO_OK;

            if (fits) {
                memcpy(buffer->items + buffer->count, &header, sizeof(header));
                buffer->count += sizeof(header);

                memcpy(buffer->items + buffer->count, file.data + offset,
                       payload);

                buffer->count += payload;
            }

            if (fits) {
                (void)mano_server_packet_enqueue(
                    peer->net_peer, MANO_MSG_RESOURCE_PART, buffer->items,
                    buffer->count, false);

                peer->recent_transfers[peer->recent_transfer_cursor].ticks =
                    mano_net_ticks();

                memcpy(
                    peer->recent_transfers[peer->recent_transfer_cursor].hash,
                    transfer->hash, MANO_HASH_SIZE);

                peer->recent_transfer_cursor =
                    (uint8_t)((peer->recent_transfer_cursor + 1U) %
                              MANO_SERVER_RECENT_TRANSFER_LIMIT);

                ++transfer->index;
                ++chunks;
            }

            free(file.data);

            if (transfer->index >= transfer->chunk_count) {
                MANO_NET_LIST_REMOVE_AT(&peer->transfers, index);
            } else {
                ++index;
            }
        }
    }
}
