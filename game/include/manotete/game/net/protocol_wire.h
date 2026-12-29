#ifndef MANO_GAME_NET_PROTOCOL_WIRE_H
#define MANO_GAME_NET_PROTOCOL_WIRE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/protocol_wire_types.h"

/// How many catalog rows one batched packet carries.
#define MANO_CATALOG_BATCH_LIMIT 64U

/// Appends one room snapshot to `packet` as tag-length-value fields, carrying
/// every string at its stored length so a quiet room ships a small packet.
/// @param room Snapshot to encode; must not be NULL.
/// @param packet Destination byte list; must not be NULL.
/// @return OK, or ERR_ALLOC when the packet cannot grow.
mano_status_t
mano_protocol_wire_encode_room_state(const mano_message_room_state_t *room,
                                     mano_byte_list_t *packet);

/// Reads one room snapshot. `room` stays untouched unless the whole packet is
/// well formed.
/// @param packet Borrowed packet bytes.
/// @param packet_size Byte count of `packet`.
/// @param room Receives the decoded snapshot on success.
/// @return True when the packet was well formed.
bool mano_protocol_wire_decode_room_state(const uint8_t *packet,
                                          size_t packet_size,
                                          mano_message_room_state_t *room);

/// Appends up to `MANO_CATALOG_BATCH_LIMIT` catalog rows as one batch packet.
/// @return OK, or ERR_ALLOC / ERR_INVALID on failure.
mano_status_t mano_protocol_wire_encode_catalog_batch(
    const mano_message_catalog_entry_t *entries, size_t count,
    mano_byte_list_t *packet);

/// Reads one catalog batch into `entries`, replacing them; a refused packet
/// leaves `entries` empty.
bool mano_protocol_wire_decode_catalog_batch(
    const uint8_t *packet, size_t packet_size,
    mano_catalog_entry_list_t *entries);

/// Appends the room's open scene cooldowns as one batch packet.
mano_status_t mano_protocol_wire_encode_cooldown_batch(
    const mano_message_cooldown_t *cooldowns, size_t count,
    mano_byte_list_t *packet);

/// Reads one cooldown batch into `cooldowns`, replacing them.
bool mano_protocol_wire_decode_cooldown_batch(const uint8_t *packet,
                                              size_t packet_size,
                                              mano_cooldown_list_t *cooldowns);

/// Packs one full or pending item list: the header followed by one fixed
/// record per item, with the header's count set to `count`.
mano_status_t
mano_protocol_wire_encode_item_list(const mano_message_item_list_t *header,
                                    const mano_message_item_record_t *records,
                                    size_t count, mano_byte_list_t *packet);

/// Reads one item list, refusing a count above `MANO_ITEM_MAX_ITEMS`, a short
/// packet or an out-of-bounds record.
bool mano_protocol_wire_decode_item_list(const uint8_t *packet,
                                         size_t packet_size,
                                         mano_message_item_list_t *header,
                                         mano_item_record_list_t *records);

/// Reserves `needed` bytes in `list`; the caller frees `list->items`.
mano_status_t mano_byte_list_reserve(mano_byte_list_t *list, size_t needed);

/// Releases `list->items` and empties `list`.
void mano_byte_list_destroy(mano_byte_list_t *list);

#endif // MANO_GAME_NET_PROTOCOL_WIRE_H
