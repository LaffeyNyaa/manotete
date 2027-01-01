#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_resource_read.h"
#include "manotete/game/net/server_resources.h"
#include "manotete/game/net/server_state_accessors.h"

mano_status_t mano_server_read_submit(mano_server_state_t *state,
                                      uint32_t peer_id,
                                      const uint8_t hash[MANO_HASH_SIZE],
                                      const char *rel, size_t rel_size,
                                      const char *path, size_t path_size) {
    if (state == NULL || hash == NULL || path == NULL) {
        return MANO_ERR_IO;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_resource_t *resource = mano_server_resource_find(data, hash);

    if (resource == NULL || resource->available) {
        if (resource != NULL && resource->available) {
            return MANO_OK;
        }

        return MANO_ERR_IO;
    }

    if (data->reads.count >= MANO_SERVER_READS_IN_FLIGHT_LIMIT) {
        return MANO_ERR_IO;
    }

    size_t peer_reads = 0U;

    for (size_t index = 0U; index < data->reads.count; ++index) {
        if (data->reads.items[index].peer == peer_id) {
            ++peer_reads;
        }
    }

    if (peer_reads >= MANO_SERVER_READS_PER_PEER_LIMIT) {
        return MANO_ERR_IO;
    }

    for (size_t index = 0U; index < data->reads.count; ++index) {
        if (mano_net_hash_equal(data->reads.items[index].hash, hash) ==
            MANO_OK) {
            return MANO_OK;
        }
    }

    MANO_NET_LIST_PUSH(&data->reads, (mano_resource_read_t){0});
    mano_resource_read_t *read = &data->reads.items[data->reads.count - 1U];
    read->peer = peer_id;
    memcpy(read->hash, hash, MANO_HASH_SIZE);

    memcpy(read->rel, rel,
           rel_size < sizeof(read->rel) - 1U ? rel_size
                                             : sizeof(read->rel) - 1U);

    memcpy(read->path, path,
           path_size < sizeof(read->path) - 1U ? path_size
                                               : sizeof(read->path) - 1U);

    ++data->reads_in_flight;
    return MANO_OK;
}

void mano_server_read_collect(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->reads.count;) {
        mano_resource_read_t *read = &data->reads.items[index];
        uint64_t size = 0ULL;
        bool matched = false;

        if (mano_file_io_size(read->path, strlen(read->path), &size) ==
                MANO_OK &&
            size <= UINT32_MAX) {
            mano_sha256_digest_t digest;

            if (mano_sha256_hash_file(read->path, &digest) == MANO_OK) {
                memcpy(read->actual, digest.bytes, sizeof(read->actual));
                matched = memcmp(digest.bytes, read->hash, MANO_HASH_SIZE) == 0;
                read->size = (uint32_t)size;
            }
        }

        read->matched = matched;

        if (matched) {
            mano_server_resource_t *resource =
                mano_server_resource_find(data, read->hash);

            if (resource != NULL) {
                resource->available = true;
                resource->check_ticks = mano_net_ticks();

                memcpy(resource->path, read->path,
                       strlen(read->path) < sizeof(resource->path) - 1U
                           ? strlen(read->path)
                           : sizeof(resource->path) - 1U);
            }

            if (read->peer != 0U) {
                const mano_server_peer_t *peer =
                    mano_server_peer_by_id(data, read->peer);

                if (peer != NULL && peer->net_peer != NULL) {
                    (void)mano_server_packet_enqueue(
                        peer->net_peer, MANO_MSG_RESOURCE_READY, read->hash,
                        MANO_HASH_SIZE, true);
                }
            }
        }

        MANO_NET_LIST_REMOVE_AT(&data->reads, index);

        if (data->reads_in_flight > 0U) {
            --data->reads_in_flight;
        }
    }
}
