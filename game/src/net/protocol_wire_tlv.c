#include "manotete/game/net/protocol_wire_tlv.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/net/wire_writer.h"

#define MANO_WIRE_LIMIT_BYTE 255U
#define MANO_WIRE_LIMIT_SMALL 65535U

mano_status_t mano_byte_list_reserve(mano_byte_list_t *list, size_t needed) {
    if (list == NULL || needed > MANO_WIRE_LIMIT_SMALL * 64U) {
        return MANO_ERR_INVALID;
    }

    if (needed <= list->capacity) {
        return MANO_OK;
    }

    size_t grown = list->capacity != 0U ? list->capacity : 256U;

    while (grown < needed) {
        grown *= 2U;
    }

    uint8_t *items = realloc(list->items, grown);

    if (items == NULL) {
        return MANO_ERR_ALLOC;
    }

    list->items = items;
    list->capacity = grown;
    return MANO_OK;
}

void mano_byte_list_destroy(mano_byte_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_status_t mano_wire_tlv_push(mano_wire_tlv_writer_t *writer,
                                 const uint8_t *data, size_t size) {
    if (mano_byte_list_reserve(writer->packet, writer->packet->count + size) !=
        MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    memcpy(writer->packet->items + writer->packet->count, data, size);
    writer->packet->count += size;
    return MANO_OK;
}

mano_status_t mano_wire_tlv_byte(mano_wire_tlv_writer_t *writer,
                                 uint8_t value) {
    return mano_wire_tlv_push(writer, &value, 1U);
}

mano_status_t mano_wire_tlv_small(mano_wire_tlv_writer_t *writer,
                                  uint16_t value) {
    uint8_t bytes[2];
    mano_bytes_put_u16_le(bytes, value);
    return mano_wire_tlv_push(writer, bytes, sizeof(bytes));
}

mano_status_t mano_wire_tlv_number(mano_wire_tlv_writer_t *writer,
                                   uint32_t value) {
    uint8_t bytes[4];
    mano_bytes_put_u32_le(bytes, value);
    return mano_wire_tlv_push(writer, bytes, sizeof(bytes));
}

mano_status_t mano_wire_tlv_head(mano_wire_tlv_writer_t *writer, uint8_t tag,
                                 uint16_t length) {
    return mano_wire_tlv_byte(writer, tag) &&
           mano_wire_tlv_small(writer, length);
}

mano_status_t mano_wire_tlv_field_byte(mano_wire_tlv_writer_t *writer,
                                       uint8_t tag, uint8_t value) {
    return mano_wire_tlv_head(writer, tag, 1U) &&
           mano_wire_tlv_byte(writer, value);
}

mano_status_t mano_wire_tlv_field_number(mano_wire_tlv_writer_t *writer,
                                         uint8_t tag, uint32_t value) {
    return mano_wire_tlv_head(writer, tag, 4U) &&
           mano_wire_tlv_number(writer, value);
}

mano_status_t mano_wire_tlv_field_text(mano_wire_tlv_writer_t *writer,
                                       uint8_t tag, const char *text,
                                       size_t size) {
    if (size > MANO_WIRE_LIMIT_SMALL) {
        return MANO_ERR_INVALID;
    }

    return mano_wire_tlv_head(writer, tag, (uint16_t)size) &&
           (size == 0U ||
            mano_wire_tlv_push(writer, (const uint8_t *)text, size));
}

mano_status_t mano_wire_tlv_prefixed(mano_wire_tlv_writer_t *writer,
                                     const char *field, size_t capacity) {
    size_t size = 0U;
    const char *text = mano_wire_text(field, capacity, &size);

    if (size > MANO_WIRE_LIMIT_BYTE) {
        return MANO_ERR_INVALID;
    }

    return mano_wire_tlv_byte(writer, (uint8_t)size) &&
           (size == 0U ||
            mano_wire_tlv_push(writer, (const uint8_t *)text, size));
}

mano_status_t mano_wire_tlv_prefixed_wide(mano_wire_tlv_writer_t *writer,
                                          const char *field, size_t capacity) {
    size_t size = 0U;
    const char *text = mano_wire_text(field, capacity, &size);

    if (size > MANO_WIRE_LIMIT_SMALL) {
        return MANO_ERR_INVALID;
    }

    return mano_wire_tlv_small(writer, (uint16_t)size) &&
           (size == 0U ||
            mano_wire_tlv_push(writer, (const uint8_t *)text, size));
}

void mano_wire_tlv_reader_init(mano_wire_tlv_reader_t *reader,
                               const uint8_t *bytes, size_t size) {
    reader->bytes = bytes;
    reader->size = size;
    reader->offset = 0U;
    reader->failed = bytes == NULL && size != 0U;
}

size_t mano_wire_tlv_remaining(const mano_wire_tlv_reader_t *reader) {
    return reader->size - reader->offset;
}

mano_status_t mano_wire_tlv_read_raw(mano_wire_tlv_reader_t *reader,
                                     size_t count, const uint8_t **out) {
    if (reader->failed || count > mano_wire_tlv_remaining(reader)) {
        reader->failed = true;
        return MANO_ERR_IO;
    }

    *out = reader->bytes + reader->offset;
    reader->offset += count;
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_byte(mano_wire_tlv_reader_t *reader,
                                      uint8_t *out) {
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_raw(reader, 1U, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    *out = bytes[0];
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_small(mano_wire_tlv_reader_t *reader,
                                       uint16_t *out) {
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_raw(reader, 2U, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    *out = mano_bytes_get_u16_le(bytes);
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_number(mano_wire_tlv_reader_t *reader,
                                        uint32_t *out) {
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_raw(reader, 4U, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    *out = mano_bytes_get_u32_le(bytes);
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_prefixed(mano_wire_tlv_reader_t *reader,
                                          char *field, size_t capacity) {
    uint8_t length = 0U;
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_byte(reader, &length) != MANO_OK ||
        mano_wire_tlv_read_raw(reader, length, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_t *writer = mano_wire_writer_create(field, capacity);

    if (writer == NULL) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_copy(writer, (const char *)bytes, length);
    mano_wire_writer_destroy(writer);
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_prefixed_wide(mano_wire_tlv_reader_t *reader,
                                               char *field, size_t capacity) {
    uint16_t length = 0U;
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_small(reader, &length) != MANO_OK ||
        mano_wire_tlv_read_raw(reader, length, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_t *writer = mano_wire_writer_create(field, capacity);

    if (writer == NULL) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_copy(writer, (const char *)bytes, length);
    mano_wire_writer_destroy(writer);
    return MANO_OK;
}

mano_status_t mano_wire_tlv_read_whole(mano_wire_tlv_reader_t *reader,
                                       char *field, size_t capacity) {
    const uint8_t *bytes = NULL;
    const size_t length = mano_wire_tlv_remaining(reader);

    if (mano_wire_tlv_read_raw(reader, length, &bytes) != MANO_OK) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_t *writer = mano_wire_writer_create(field, capacity);

    if (writer == NULL) {
        return MANO_ERR_IO;
    }

    mano_wire_writer_copy(writer, (const char *)bytes, length);
    mano_wire_writer_destroy(writer);
    return MANO_OK;
}

bool mano_wire_tlv_next_field(mano_wire_tlv_reader_t *scan, uint8_t *tag,
                              mano_wire_tlv_reader_t *value) {
    uint8_t field_tag = 0U;
    uint16_t length = 0U;
    const uint8_t *bytes = NULL;

    if (mano_wire_tlv_read_byte(scan, &field_tag) != MANO_OK ||
        mano_wire_tlv_read_small(scan, &length) != MANO_OK ||
        mano_wire_tlv_read_raw(scan, length, &bytes) != MANO_OK) {
        return false;
    }

    mano_wire_tlv_reader_init(value, bytes, length);
    *tag = field_tag;
    return true;
}
