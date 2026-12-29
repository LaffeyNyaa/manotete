#include "manotete/game/net/server_resources.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"

mano_server_resource_t *
mano_server_resource_find(mano_server_data_t *data,
                          const uint8_t hash[MANO_HASH_SIZE]) {
    if (data == NULL || hash == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->resources.count; ++index) {
        if (mano_net_hash_equal(data->resources.items[index].hash, hash)) {
            return &data->resources.items[index];
        }
    }

    return NULL;
}

void mano_server_resource_drop_incoming(mano_server_resource_t *resource) {
    if (resource == NULL) {
        return;
    }

    free(resource->incoming);
    resource->incoming = NULL;
    resource->incoming_count = 0U;
    resource->incoming_capacity = 0U;
    resource->incoming_chunks = 0U;
    resource->incoming_chunk_count = 0U;
    resource->incoming_accounted = 0U;
    resource->uploading_peer = 0U;
}

bool mano_server_resource_referenced(const mano_server_data_t *data,
                                     const uint8_t hash[MANO_HASH_SIZE]) {
    if (data == NULL || hash == NULL) {
        return false;
    }

    for (size_t index = 0U; index < data->catalog.count; ++index) {
        if (mano_net_hash_equal(data->catalog.items[index].hash, hash)) {
            return true;
        }
    }

    return false;
}
