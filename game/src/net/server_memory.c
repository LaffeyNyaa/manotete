#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/memory.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_server_reclaim_resources(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    if (now - data->last_reclaim < MANO_SERVER_RECLAIM_INTERVAL_MS) {
        return;
    }

    data->last_reclaim = now;

    /* A cached resource stays resident while a catalog row or an active
       transfer still names it; unreferenced partial buffers are released. */
    for (size_t index = 0U; index < data->resources.count;) {
        mano_server_resource_t *resource = &data->resources.items[index];

        const bool referenced =
            mano_server_catalog_find_hash(data, resource->hash) != NULL;

        const bool loaded =
            resource->available || resource->incoming_count > 0U;

        if (!referenced && !loaded) {
            MANO_NET_LIST_REMOVE_AT(&data->resources, index);
            continue;
        }

        if (!referenced && resource->available &&
            now - resource->check_ticks >= MANO_SERVER_RESOURCE_CHECK_MAX_MS) {
            free(resource->incoming);
            resource->incoming = NULL;
            resource->incoming_count = 0U;
            resource->incoming_capacity = 0U;
            resource->available = false;
        }

        ++index;
    }
}

void mano_server_log_memory(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    if (data->last_memory_log != 0ULL &&
        now - data->last_memory_log < MANO_SERVER_MEMORY_LOG_INTERVAL_MS) {
        return;
    }

    data->last_memory_log = now;

    size_t resident = 0U;

    if (!mano_memory_resident_bytes(&resident)) {
        return;
    }

    size_t peak = resident;
    (void)mano_memory_peak_resident_bytes(&peak);

    size_t outbound = 0U;

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        for (size_t transfer = 0U; transfer < peer->transfers.count;
             ++transfer) {
            const mano_server_transfer_t *sent =
                &peer->transfers.items[transfer];

            const size_t remaining =
                (size_t)sent->chunk_count * MANO_CHUNK_SIZE > sent->size
                    ? sent->size
                    : (size_t)sent->chunk_count * MANO_CHUNK_SIZE;

            outbound += remaining > (size_t)sent->index * MANO_CHUNK_SIZE
                            ? remaining - (size_t)sent->index * MANO_CHUNK_SIZE
                            : 0U;
        }
    }

    const size_t megabyte = 1024U * 1024U;

    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logServerMemory",
                          (unsigned long long)(resident / megabyte),
                          (unsigned long long)(peak / megabyte),
                          (unsigned long long)data->peers.count,
                          (unsigned long long)data->resources.count,
                          (unsigned long long)(data->upload_used / megabyte),
                          (unsigned long long)(outbound / megabyte),
                          (unsigned long long)data->script_rows.count,
                          (unsigned long long)data->playback.lines.count);
}
