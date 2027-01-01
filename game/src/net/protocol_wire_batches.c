#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/protocol_wire_tlv.h"

#define MANO_WIRE_TAG_BATCH 1U
#define MANO_WIRE_LIMIT_SMALL 65535U

mano_status_t mano_protocol_wire_encode_catalog_batch(
    const mano_message_catalog_entry_t *entries, size_t count,
    mano_byte_list_t *packet) {
    if (packet == NULL || (entries == NULL && count != 0U) ||
        count > MANO_CATALOG_BATCH_LIMIT) {
        return MANO_ERR_INVALID;
    }

    mano_wire_tlv_writer_t writer = {packet};

    if (mano_wire_tlv_head(&writer, MANO_WIRE_TAG_BATCH, 0U) != MANO_OK ||
        mano_wire_tlv_small(&writer, (uint16_t)count) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const size_t length_at = packet->count - 3U;
    const size_t body_start = packet->count;

    for (size_t index = 0U; index < count; ++index) {
        const mano_message_catalog_entry_t *entry = &entries[index];

        if (mano_wire_tlv_push(&writer, entry->hash, MANO_HASH_SIZE) !=
                MANO_OK ||
            mano_wire_tlv_number(&writer, entry->size) != MANO_OK ||
            mano_wire_tlv_number(&writer, entry->owner) != MANO_OK ||
            mano_wire_tlv_byte(&writer, entry->kind) != MANO_OK ||
            mano_wire_tlv_byte(&writer, entry->available) != MANO_OK ||
            mano_wire_tlv_prefixed_wide(&writer, entry->rel,
                                        MANO_NET_REL_CAPACITY) != MANO_OK) {
            return MANO_ERR_ALLOC;
        }
    }

    const size_t body = packet->count - body_start;

    if (body > MANO_WIRE_LIMIT_SMALL) {
        return MANO_ERR_RANGE;
    }

    const uint16_t length = (uint16_t)body;
    packet->items[length_at] = (uint8_t)(length & 0xFFU);
    packet->items[length_at + 1U] = (uint8_t)(length >> 8U);
    return MANO_OK;
}

static mano_status_t read_catalog_row(mano_wire_tlv_reader_t *value,
                                      mano_message_catalog_entry_t *entry) {
    const uint8_t *hash = NULL;

    if (mano_wire_tlv_read_raw(value, MANO_HASH_SIZE, &hash) != MANO_OK) {
        return MANO_ERR_IO;
    }

    memcpy(entry->hash, hash, MANO_HASH_SIZE);

    return mano_wire_tlv_read_number(value, &entry->size) &&
           mano_wire_tlv_read_number(value, &entry->owner) == MANO_OK &&
           mano_wire_tlv_read_byte(value, &entry->kind) == MANO_OK &&
           mano_wire_tlv_read_byte(value, &entry->available) == MANO_OK &&
           mano_wire_tlv_read_prefixed_wide(value, entry->rel,
                                            MANO_NET_REL_CAPACITY);
}

static mano_status_t read_catalog_entries(mano_wire_tlv_reader_t *value,
                                          mano_catalog_entry_list_t *rows) {
    uint16_t count = 0U;

    if (mano_wire_tlv_read_small(value, &count) != MANO_OK ||
        count > MANO_CATALOG_BATCH_LIMIT) {
        return MANO_ERR_IO;
    }

    mano_message_catalog_entry_t *items = malloc(count * sizeof(*items));

    if (items == NULL && count != 0U) {
        return MANO_ERR_IO;
    }

    for (uint16_t index = 0U; index < count; ++index) {
        memset(&items[index], 0, sizeof(items[index]));

        if (read_catalog_row(value, &items[index]) != MANO_OK) {
            free(items);
            return MANO_ERR_IO;
        }
    }

    free(rows->items);
    rows->items = items;
    rows->count = count;
    rows->capacity = count;
    return MANO_OK;
}

static mano_status_t read_cooldown_rows(mano_wire_tlv_reader_t *value,
                                        mano_cooldown_list_t *rows) {
    uint16_t count = 0U;

    if (mano_wire_tlv_read_small(value, &count) != MANO_OK ||
        count > MANO_MAX_SCENES) {
        return MANO_ERR_IO;
    }

    mano_message_cooldown_t *items = malloc(count * sizeof(*items));

    if (items == NULL && count != 0U) {
        return MANO_ERR_IO;
    }

    for (uint16_t index = 0U; index < count; ++index) {
        if (mano_wire_tlv_read_number(value, (uint32_t *)&items[index].scene) !=
                MANO_OK ||
            mano_wire_tlv_read_number(value, &items[index].remaining_ms) !=
                MANO_OK) {
            free(items);
            return MANO_ERR_IO;
        }
    }

    free(rows->items);
    rows->items = items;
    rows->count = count;
    rows->capacity = count;
    return MANO_OK;
}

mano_status_t
mano_protocol_wire_decode_catalog_batch(const uint8_t *packet,
                                        size_t packet_size,
                                        mano_catalog_entry_list_t *entries) {
    if (entries == NULL) {
        return MANO_ERR_PARSE;
    }

    free(entries->items);
    entries->items = NULL;
    entries->count = 0U;
    entries->capacity = 0U;

    mano_wire_tlv_reader_t scan;
    mano_wire_tlv_reader_init(&scan, packet, packet_size);

    while (mano_wire_tlv_remaining(&scan) > 0U) {
        uint8_t tag = 0U;
        mano_wire_tlv_reader_t value;

        if (!mano_wire_tlv_next_field(&scan, &tag, &value)) {
            return MANO_ERR_PARSE;
        }

        if (tag == MANO_WIRE_TAG_BATCH) {
            return read_catalog_entries(&value, entries) &&
                   entries->count != 0U;
        }
    }

    return MANO_ERR_PARSE;
}

mano_status_t mano_protocol_wire_encode_cooldown_batch(
    const mano_message_cooldown_t *cooldowns, size_t count,
    mano_byte_list_t *packet) {
    if (packet == NULL || (cooldowns == NULL && count != 0U) ||
        count > MANO_MAX_SCENES) {
        return MANO_ERR_INVALID;
    }

    mano_wire_tlv_writer_t writer = {packet};

    if (mano_wire_tlv_head(&writer, MANO_WIRE_TAG_BATCH, 0U) != MANO_OK ||
        mano_wire_tlv_small(&writer, (uint16_t)count) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    const size_t length_at = packet->count - 3U;
    const size_t body_start = packet->count;

    for (size_t index = 0U; index < count; ++index) {
        if (mano_wire_tlv_number(&writer, (uint32_t)cooldowns[index].scene) !=
                MANO_OK ||
            mano_wire_tlv_number(&writer, cooldowns[index].remaining_ms) !=
                MANO_OK) {
            return MANO_ERR_ALLOC;
        }
    }

    const size_t body = packet->count - body_start;

    if (body > MANO_WIRE_LIMIT_SMALL) {
        return MANO_ERR_RANGE;
    }

    const uint16_t length = (uint16_t)body;
    packet->items[length_at] = (uint8_t)(length & 0xFFU);
    packet->items[length_at + 1U] = (uint8_t)(length >> 8U);
    return MANO_OK;
}

mano_status_t
mano_protocol_wire_decode_cooldown_batch(const uint8_t *packet,
                                         size_t packet_size,
                                         mano_cooldown_list_t *cooldowns) {
    if (cooldowns == NULL) {
        return MANO_ERR_PARSE;
    }

    free(cooldowns->items);
    cooldowns->items = NULL;
    cooldowns->count = 0U;
    cooldowns->capacity = 0U;

    mano_wire_tlv_reader_t scan;
    mano_wire_tlv_reader_init(&scan, packet, packet_size);

    while (mano_wire_tlv_remaining(&scan) > 0U) {
        uint8_t tag = 0U;
        mano_wire_tlv_reader_t value;

        if (!mano_wire_tlv_next_field(&scan, &tag, &value)) {
            return MANO_ERR_PARSE;
        }

        if (tag == MANO_WIRE_TAG_BATCH) {
            return read_cooldown_rows(&value, cooldowns) &&
                   cooldowns->count != 0U;
        }
    }

    return MANO_ERR_PARSE;
}

mano_status_t
mano_protocol_wire_encode_item_list(const mano_message_item_list_t *header,
                                    const mano_message_item_record_t *records,
                                    size_t count, mano_byte_list_t *packet) {
    if (header == NULL || packet == NULL || (records == NULL && count != 0U) ||
        count > MANO_ITEM_MAX_ITEMS) {
        return MANO_ERR_INVALID;
    }

    const size_t needed = sizeof(*header) + count * sizeof(*records);

    if (mano_byte_list_reserve(packet, needed) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    mano_message_item_list_t wire = *header;
    wire.count = (uint32_t)count;
    memcpy(packet->items + packet->count, &wire, sizeof(wire));

    memcpy(packet->items + packet->count + sizeof(wire), records,
           count * sizeof(*records));

    packet->count += needed;
    return MANO_OK;
}

mano_status_t
mano_protocol_wire_decode_item_list(const uint8_t *packet, size_t packet_size,
                                    mano_message_item_list_t *header,
                                    mano_item_record_list_t *records) {
    if (header == NULL || records == NULL || packet == NULL ||
        packet_size < sizeof(*header)) {
        return MANO_ERR_PARSE;
    }

    free(records->items);
    records->items = NULL;
    records->count = 0U;
    records->capacity = 0U;

    mano_message_item_list_t wire;
    memcpy(&wire, packet, sizeof(wire));

    if (wire.count > MANO_ITEM_MAX_ITEMS) {
        return MANO_ERR_PARSE;
    }

    const size_t body = (size_t)wire.count * sizeof(mano_message_item_record_t);

    if (body > packet_size - sizeof(wire)) {
        return MANO_ERR_PARSE;
    }

    mano_message_item_record_t *items = malloc(body);

    if (body != 0U && items == NULL) {
        return MANO_ERR_PARSE;
    }

    memcpy(items, packet + sizeof(wire), body);

    for (size_t index = 0U; index < wire.count; ++index) {
        if (!mano_item_record_valid(&items[index])) {
            free(items);
            return MANO_ERR_PARSE;
        }
    }

    *header = wire;
    records->items = items;
    records->count = wire.count;
    records->capacity = wire.count;
    return MANO_OK;
}
