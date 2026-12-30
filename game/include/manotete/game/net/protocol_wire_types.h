#ifndef MANO_GAME_NET_PROTOCOL_WIRE_TYPES_H
#define MANO_GAME_NET_PROTOCOL_WIRE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_chat_types.h"
#include "manotete/game/net/protocol_item_types.h"
#include "manotete/game/net/protocol_resource_types.h"

/// A growable byte array used for encoded wire packets.
typedef struct mano_byte_list {
    uint8_t *items;
    size_t count;
    size_t capacity;
} mano_byte_list_t;

/// The tag-length-value primitives shared by the bulk wire packets. A writer
/// borrows a growable byte list; a reader borrows a packet buffer.
typedef struct mano_wire_tlv_writer {
    mano_byte_list_t *packet;
} mano_wire_tlv_writer_t;

typedef struct mano_wire_tlv_reader {
    const uint8_t *bytes;
    size_t size;
    size_t offset;
    bool failed;
} mano_wire_tlv_reader_t;

/// One decoded batch of catalog rows.
typedef struct mano_catalog_entry_list {
    mano_message_catalog_entry_t *items;
    size_t count;
    size_t capacity;
} mano_catalog_entry_list_t;

/// One decoded batch of scene cooldowns.
typedef struct mano_cooldown_list {
    mano_message_cooldown_t *items;
    size_t count;
    size_t capacity;
} mano_cooldown_list_t;

/// One decoded item list.
typedef struct mano_item_record_list {
    mano_message_item_record_t *items;
    size_t count;
    size_t capacity;
} mano_item_record_list_t;

#endif // MANO_GAME_NET_PROTOCOL_WIRE_TYPES_H
