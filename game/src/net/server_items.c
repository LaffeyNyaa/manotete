#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_server_handle_item_list_request(mano_server_state_t *state,
                                          uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->hello) {
        return;
    }

    const size_t count = data->items.count;

    const size_t limit =
        count < MANO_ITEM_MAX_ITEMS ? count : MANO_ITEM_MAX_ITEMS;

    mano_message_item_list_t header;
    memset(&header, 0, sizeof(header));
    header.generation = data->item_generation;
    header.count = (uint32_t)limit;
    header.pending = data->pending_active ? 1U : 0U;

    mano_item_record_list_t records = {0};

    for (size_t index = 0U; index < limit; ++index) {
        const mano_item_definition_t *definition = &data->items.items[index];
        mano_message_item_record_t record;
        memset(&record, 0, sizeof(record));
        record.id = definition->id;
        record.scene = definition->where.scene;
        record.location_kind = (uint8_t)definition->where.kind;
        record.has_image = definition->has_image ? 1U : 0U;
        record.image_size = definition->image_size;
        memcpy(record.image_hash, definition->image_hash.bytes, MANO_HASH_SIZE);

        if (definition->name != NULL) {
            memcpy(
                record.name, definition->name,
                mano_text_length(definition->name, sizeof(record.name) - 1U));
        }

        if (definition->description != NULL) {
            memcpy(record.description, definition->description,
                   mano_text_length(definition->description,
                                    sizeof(record.description) - 1U));
        }

        if (definition->where.character_id != NULL) {
            memcpy(record.character_id, definition->where.character_id,
                   mano_text_length(definition->where.character_id,
                                    sizeof(record.character_id) - 1U));
        }

        if (definition->where.player_uuid != NULL) {
            memcpy(record.player_uuid, definition->where.player_uuid,
                   mano_text_length(definition->where.player_uuid,
                                    sizeof(record.player_uuid) - 1U));
        }

        if (definition->where.nickname != NULL) {
            memcpy(record.nickname, definition->where.nickname,
                   mano_text_length(definition->where.nickname,
                                    sizeof(record.nickname) - 1U));
        }

        if (definition->where.character_name != NULL) {
            memcpy(record.character_name, definition->where.character_name,
                   mano_text_length(definition->where.character_name,
                                    sizeof(record.character_name) - 1U));
        }

        MANO_NET_LIST_PUSH(&records, record);
    }

    mano_byte_list_t *buffer = mano_server_packet_catalog_buffer(state);

    if (buffer != NULL) {
        buffer->count = 0U;

        if (mano_protocol_wire_encode_item_list(
                &header, records.items, records.count, buffer) == MANO_OK) {
            (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_ITEM_LIST,
                                             buffer->items, buffer->count,
                                             true);
        }
    }

    MANO_NET_LIST_DESTROY(&records);
}

static mano_status_t mano_item_admin_guard(mano_server_state_t *state,
                                           uint32_t peer_id) {
    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer != NULL && peer->admin && peer->ingame) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

static void mano_item_send_result(mano_server_state_t *state, uint32_t peer_id,
                                  uint8_t action, uint8_t reason, uint32_t id) {
    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer == NULL || peer->net_peer == NULL) {
        return;
    }

    mano_message_item_result_t result;
    memset(&result, 0, sizeof(result));
    result.ok = reason == MANO_ITEM_ERROR_NONE ? 1U : 0U;
    result.action = action;
    result.reason = reason;
    result.item_id = id;

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_ITEM_RESULT,
                                     &result, sizeof(result), true);
}

static int mano_find_item_index(const mano_server_data_t *data, uint32_t id) {
    for (size_t index = 0U; index < data->items.count; ++index) {
        if (data->items.items[index].id == id) {
            return (int)index;
        }
    }

    return -1;
}

void mano_server_handle_item_create(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size) {
    if (state == NULL || data == NULL ||
        size < sizeof(mano_message_item_record_t) ||
        mano_item_admin_guard(state, peer_id) != MANO_OK) {
        return;
    }

    mano_server_data_t *server_data = mano_server_state_data(state);

    const mano_message_item_record_t *record =
        (const mano_message_item_record_t *)data;

    if (record->name[0] == '\0' ||
        server_data->items.count >= MANO_ITEM_MAX_ITEMS) {
        mano_item_send_result(state, peer_id, 0U,
                              record->name[0] == '\0'
                                  ? MANO_ITEM_ERROR_INVALIDNAME
                                  : MANO_ITEM_ERROR_CAPACITY,
                              0U);

        return;
    }

    MANO_NET_LIST_PUSH(&server_data->items, (mano_item_definition_t){0});

    mano_item_definition_t *definition =
        &server_data->items.items[server_data->items.count - 1U];

    definition->id = ++server_data->item_next_id;

    definition->name = mano_net_str_dup(
        record->name, mano_text_length(record->name, sizeof(record->name)));

    definition->description = mano_net_str_dup(
        record->description,
        mano_text_length(record->description, sizeof(record->description)));

    definition->has_image = record->has_image != 0U;
    memcpy(definition->image_hash.bytes, record->image_hash, MANO_HASH_SIZE);
    definition->image_size = record->image_size;
    definition->where.kind = (mano_item_location_kind_t)record->location_kind;
    definition->where.scene = record->scene;

    if (record->character_id[0] != '\0') {
        definition->where.character_id =
            mano_net_str_dup(record->character_id,
                             mano_text_length(record->character_id,
                                              sizeof(record->character_id)));
    }

    if (record->player_uuid[0] != '\0') {
        definition->where.player_uuid = mano_net_str_dup(
            record->player_uuid,
            mano_text_length(record->player_uuid, sizeof(record->player_uuid)));
    }

    if (record->nickname[0] != '\0') {
        definition->where.nickname = mano_net_str_dup(
            record->nickname,
            mano_text_length(record->nickname, sizeof(record->nickname)));
    }

    if (record->character_name[0] != '\0') {
        definition->where.character_name =
            mano_net_str_dup(record->character_name,
                             mano_text_length(record->character_name,
                                              sizeof(record->character_name)));
    }

    ++server_data->item_generation;

    mano_item_send_result(state, peer_id, 1U, MANO_ITEM_ERROR_NONE,
                          definition->id);

    mano_server_handle_item_list_request(state, 0U);
}

void mano_server_handle_item_update(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size) {
    if (state == NULL || data == NULL ||
        size < sizeof(mano_message_item_record_t) ||
        mano_item_admin_guard(state, peer_id) != MANO_OK) {
        return;
    }

    const mano_message_item_record_t *record =
        (const mano_message_item_record_t *)data;

    mano_server_data_t *server_data = mano_server_state_data(state);
    const int index = mano_find_item_index(server_data, record->id);

    if (index < 0) {
        mano_item_send_result(state, peer_id, 2U, MANO_ITEM_ERROR_NOTFOUND,
                              record->id);

        return;
    }

    if (record->name[0] == '\0') {
        mano_item_send_result(state, peer_id, 2U, MANO_ITEM_ERROR_INVALIDNAME,
                              record->id);

        return;
    }

    mano_item_definition_t *definition =
        &server_data->items.items[(size_t)index];

    char *name = mano_net_str_dup(
        record->name, mano_text_length(record->name, sizeof(record->name)));

    char *description = mano_net_str_dup(
        record->description,
        mano_text_length(record->description, sizeof(record->description)));

    if (name != NULL) {
        free(definition->name);
        definition->name = name;
    }

    if (description != NULL) {
        free(definition->description);
        definition->description = description;
    }

    definition->where.kind = (mano_item_location_kind_t)record->location_kind;
    definition->where.scene = record->scene;
    definition->has_image = record->has_image != 0U;
    definition->image_size = record->image_size;
    memcpy(definition->image_hash.bytes, record->image_hash, MANO_HASH_SIZE);
    ++server_data->item_generation;

    mano_item_send_result(state, peer_id, 2U, MANO_ITEM_ERROR_NONE,
                          definition->id);

    mano_server_handle_item_list_request(state, 0U);
}

void mano_server_handle_item_delete(mano_server_state_t *state,
                                    uint32_t peer_id, uint32_t id) {
    if (mano_item_admin_guard(state, peer_id) != MANO_OK) {
        return;
    }

    mano_server_data_t *server_data = mano_server_state_data(state);
    const int index = mano_find_item_index(server_data, id);

    if (index < 0) {
        mano_item_send_result(state, peer_id, 3U, MANO_ITEM_ERROR_NOTFOUND, id);
        return;
    }

    mano_item_definition_destroy(&server_data->items.items[(size_t)index]);
    MANO_NET_LIST_REMOVE_AT(&server_data->items, (size_t)index);
    ++server_data->item_generation;
    mano_item_send_result(state, peer_id, 3U, MANO_ITEM_ERROR_NONE, id);
    mano_server_handle_item_list_request(state, 0U);
}

void mano_server_handle_item_sync_confirm(mano_server_state_t *state,
                                          uint32_t peer_id,
                                          uint32_t generation) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (generation != data->item_generation) {
        return;
    }

    for (size_t index = 0U; index < data->pending_confirmed_count; ++index) {
        if (data->pending_confirmed[index] == peer_id) {
            return;
        }
    }

    uint32_t *grown =
        realloc(data->pending_confirmed,
                (data->pending_confirmed_count + 1U) * sizeof(*grown));

    if (grown == NULL) {
        return;
    }

    data->pending_confirmed = grown;
    grown[data->pending_confirmed_count++] = peer_id;
}
