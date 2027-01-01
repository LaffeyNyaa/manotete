#include "manotete/game/net/server_catalog.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_peers.h"
#include "manotete/game/net/server_state_accessors.h"

mano_status_t mano_server_catalog_add(mano_server_state_t *state,
                                      const mano_message_upload_offer_t *offer,
                                      uint32_t provider) {
    if (state == NULL || offer == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || data->catalog.count >= MANO_SERVER_CATALOG_LIMIT) {
        return MANO_ERR_ALLOC;
    }

    if (!mano_server_peer_offer_due(mano_server_peer_by_id(data, offer->owner),
                                    mano_net_ticks())) {
        return MANO_ERR_ALLOC;
    }

    size_t owner_rows = 0U;

    for (size_t index = 0U; index < data->catalog.count; ++index) {
        if (data->catalog.items[index].owner == offer->owner) {
            ++owner_rows;
        }

        if (mano_net_hash_equal(data->catalog.items[index].hash, offer->hash) ==
            MANO_OK) {
            return MANO_OK;
        }
    }

    if (owner_rows >= MANO_SERVER_CATALOG_LIMIT_PER_PEER) {
        return MANO_ERR_ALLOC;
    }

    mano_server_catalog_entry_t *entry = mano_server_catalog_find(
        data, offer->owner, offer->rel,
        mano_text_length(offer->rel, sizeof(offer->rel)));

    if (entry == NULL) {
        MANO_NET_LIST_PUSH(&data->catalog, (mano_server_catalog_entry_t){0});
        entry = &data->catalog.items[data->catalog.count - 1U];
    }

    memcpy(entry->hash, offer->hash, sizeof(entry->hash));
    entry->size = offer->size;
    entry->owner = offer->owner;
    entry->provider = provider;
    entry->kind = offer->kind;

    memcpy(entry->rel, offer->rel,
           mano_text_length(offer->rel, sizeof(entry->rel)));

    if (mano_server_resource_by_hash(data, offer->hash) == NULL) {
        MANO_NET_LIST_PUSH(&data->resources, (mano_server_resource_t){0});

        mano_server_resource_t *resource =
            &data->resources.items[data->resources.count - 1U];

        memcpy(resource->hash, offer->hash, sizeof(resource->hash));
        resource->size = offer->size;

        memcpy(resource->rel, entry->rel,
               mano_text_length(entry->rel, sizeof(resource->rel)));
    }

    ++data->catalog_seq;
    return MANO_OK;
}

void mano_server_catalog_remove_owner(mano_server_state_t *state,
                                      uint32_t owner) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    for (size_t index = 0U; index < data->catalog.count;) {
        if (data->catalog.items[index].owner == owner) {
            MANO_NET_LIST_REMOVE_AT(&data->catalog, index);
        } else {
            ++index;
        }
    }

    for (size_t index = 0U; index < data->resources.count;) {
        if (data->resources.items[index].uploading_peer == owner &&
            !data->resources.items[index].available) {
            free(data->resources.items[index].incoming);
            MANO_NET_LIST_REMOVE_AT(&data->resources, index);
        } else {
            ++index;
        }
    }

    ++data->catalog_seq;
}

size_t mano_server_catalog_send_batch(mano_server_state_t *state,
                                      uint32_t peer_id, size_t offset) {
    if (state == NULL) {
        return 0U;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_byte_list_t *buffer = mano_server_packet_catalog_buffer(state);

    if (data == NULL || buffer == NULL || offset >= data->catalog.count) {
        return offset;
    }

    const size_t limit = data->catalog.count - offset;

    const size_t count =
        limit < MANO_CATALOG_BATCH_LIMIT ? limit : MANO_CATALOG_BATCH_LIMIT;

    mano_message_catalog_entry_t entries[MANO_CATALOG_BATCH_LIMIT];

    for (size_t index = 0U; index < count; ++index) {
        const mano_server_catalog_entry_t *entry =
            &data->catalog.items[offset + index];

        entries[index] = mano_catalog_message(
            entry, mano_server_resource_by_hash(data, entry->hash));
    }

    buffer->count = 0U;

    if (mano_protocol_wire_encode_catalog_batch(entries, count, buffer) ==
        MANO_OK) {
        (void)mano_server_state_send(state, peer_id, MANO_MSG_CATALOG_ENTRY,
                                     buffer->items, buffer->count, true);

        return offset + count;
    }

    return offset;
}

void mano_server_catalog_send_all(mano_server_state_t *state,
                                  uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);
    size_t offset = 0U;

    while (offset < data->catalog.count) {
        const size_t next =
            mano_server_catalog_send_batch(state, peer_id, offset);

        if (next <= offset) {
            break;
        }

        offset = next;
    }

    mano_message_catalog_end_t end;
    memset(&end, 0, sizeof(end));
    end.count = (uint32_t)data->catalog.count;

    (void)mano_server_state_send(state, peer_id, MANO_MSG_CATALOG_END, &end,
                                 sizeof(end), true);
}
