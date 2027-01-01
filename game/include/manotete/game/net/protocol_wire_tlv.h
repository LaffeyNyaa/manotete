#ifndef MANO_GAME_NET_PROTOCOL_WIRE_TLV_H
#define MANO_GAME_NET_PROTOCOL_WIRE_TLV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_wire_types.h"

/// Reserves `needed` bytes in `list`.
mano_status_t mano_byte_list_reserve(mano_byte_list_t *list, size_t needed);

/// Releases `list->items` and empties `list`.
void mano_byte_list_destroy(mano_byte_list_t *list);

mano_status_t mano_wire_tlv_push(mano_wire_tlv_writer_t *writer,
                                 const uint8_t *data, size_t size);

mano_status_t mano_wire_tlv_byte(mano_wire_tlv_writer_t *writer, uint8_t value);
mano_status_t mano_wire_tlv_small(mano_wire_tlv_writer_t *writer,
                                  uint16_t value);
mano_status_t mano_wire_tlv_number(mano_wire_tlv_writer_t *writer,
                                   uint32_t value);

mano_status_t mano_wire_tlv_head(mano_wire_tlv_writer_t *writer, uint8_t tag,
                                 uint16_t length);

mano_status_t mano_wire_tlv_field_byte(mano_wire_tlv_writer_t *writer,
                                       uint8_t tag, uint8_t value);

mano_status_t mano_wire_tlv_field_number(mano_wire_tlv_writer_t *writer,
                                         uint8_t tag, uint32_t value);

mano_status_t mano_wire_tlv_field_text(mano_wire_tlv_writer_t *writer,
                                       uint8_t tag, const char *text,
                                       size_t size);

mano_status_t mano_wire_tlv_prefixed(mano_wire_tlv_writer_t *writer,
                                     const char *field, size_t capacity);

mano_status_t mano_wire_tlv_prefixed_wide(mano_wire_tlv_writer_t *writer,
                                          const char *field, size_t capacity);

void mano_wire_tlv_reader_init(mano_wire_tlv_reader_t *reader,
                               const uint8_t *bytes, size_t size);

size_t mano_wire_tlv_remaining(const mano_wire_tlv_reader_t *reader);

mano_status_t mano_wire_tlv_read_raw(mano_wire_tlv_reader_t *reader,
                                     size_t count, const uint8_t **out);

mano_status_t mano_wire_tlv_read_byte(mano_wire_tlv_reader_t *reader,
                                      uint8_t *out);
mano_status_t mano_wire_tlv_read_small(mano_wire_tlv_reader_t *reader,
                                       uint16_t *out);
mano_status_t mano_wire_tlv_read_number(mano_wire_tlv_reader_t *reader,
                                        uint32_t *out);

mano_status_t mano_wire_tlv_read_prefixed(mano_wire_tlv_reader_t *reader,
                                          char *field, size_t capacity);

mano_status_t mano_wire_tlv_read_prefixed_wide(mano_wire_tlv_reader_t *reader,
                                               char *field, size_t capacity);

mano_status_t mano_wire_tlv_read_whole(mano_wire_tlv_reader_t *reader,
                                       char *field, size_t capacity);

bool mano_wire_tlv_next_field(mano_wire_tlv_reader_t *scan, uint8_t *tag,
                              mano_wire_tlv_reader_t *value);

#endif // MANO_GAME_NET_PROTOCOL_WIRE_TLV_H
