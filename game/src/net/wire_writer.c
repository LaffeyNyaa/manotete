#include "manotete/game/net/wire_writer.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/protocol_resource_types.h"
#include "manotete/game/text/utf8.h"

struct mano_wire_writer {
    uint8_t *buffer;
    size_t capacity;
};

mano_wire_writer_t *mano_wire_writer_create(char *field, size_t capacity) {
    return mano_wire_writer_create_bytes((uint8_t *)field, capacity);
}

mano_wire_writer_t *mano_wire_writer_create_bytes(uint8_t *buffer,
                                                  size_t capacity) {
    if (buffer == NULL && capacity != 0U) {
        return NULL;
    }

    mano_wire_writer_t *writer = malloc(sizeof(*writer));

    if (writer == NULL) {
        return NULL;
    }

    writer->buffer = buffer;
    writer->capacity = capacity;
    return writer;
}

void mano_wire_writer_destroy(mano_wire_writer_t *writer) { free(writer); }

void mano_wire_writer_copy(mano_wire_writer_t *writer, const char *text,
                           size_t size) {
    if (writer == NULL || writer->capacity == 0U) {
        return;
    }

    if (text == NULL) {
        size = 0U;
    }

    // Cutting a multi-byte sequence in half leaves a dangling lead byte in a
    // field every receiver later counts code points in, bakes glyphs from and
    // formats locale templates into, so a truncation keeps only the code
    // points that fit whole.
    const size_t length =
        mano_text_utf8_prefix_length(text, size, writer->capacity - 1U);

    memset(writer->buffer, 0, writer->capacity);
    memcpy(writer->buffer, text, length);
}

void mano_wire_writer_frame_part(mano_wire_writer_t *writer,
                                 const uint8_t *hash,
                                 const mano_resource_chunk_header_t *part,
                                 mano_resource_part_span_t *out) {
    const uint32_t offset = part->chunk_index * (uint32_t)MANO_CHUNK_SIZE;

    const uint32_t bytes = part->total_size - offset < MANO_CHUNK_SIZE
                               ? part->total_size - offset
                               : MANO_CHUNK_SIZE;

    mano_message_resource_part_t header;
    memset(&header, 0, sizeof(header));
    memcpy(header.hash, hash, MANO_HASH_SIZE);
    header.chunk_index = part->chunk_index;
    header.chunk_count = part->chunk_count;
    header.total_size = part->total_size;
    header.bytes = (uint16_t)bytes;

    if (writer != NULL && writer->capacity >= sizeof(header)) {
        memcpy(writer->buffer, &header, sizeof(header));
    }

    if (out != NULL) {
        out->offset = offset;
        out->bytes = bytes;
    }
}

void mano_wire_writer_store_hash(const uint8_t *hash, size_t size,
                                 uint8_t *out) {
    if (hash == NULL || out == NULL) {
        return;
    }

    memset(out, 0, MANO_HASH_SIZE);
    memcpy(out, hash, size < MANO_HASH_SIZE ? size : MANO_HASH_SIZE);
}
