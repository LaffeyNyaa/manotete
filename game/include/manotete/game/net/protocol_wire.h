#ifndef MANOTETE_GAME_NET_PROTOCOL_WIRE_H
#define MANOTETE_GAME_NET_PROTOCOL_WIRE_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol_chat.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_item.h"
#include "manotete/game/net/protocol_resource.h"
#include "manotete/game/net/protocol_room.h"

/// How many catalog rows one batched packet carries: a full catalog reaches a
/// joining peer as a run of these, so one oversized packet never stalls the
/// reliable channel while every smaller join waits behind it.
inline constexpr std::size_t catalog_batch_limit = 64;

/// Variable-length packets for the bulk server-to-client messages. The room
/// snapshot once shipped every fixed array slot whether the room used them or
/// not, so one snapshot cost the same bytes at two players as at thirty-two;
/// these packets carry the same values as tag-length-value fields instead,
/// length-prefixed text and counted records. Unknown tags are skipped on read,
/// so a field may be added later without a bump.
namespace manotete::game::net {
/// Encoding and decoding of the variable-length bulk packets.
class protocol_wire {
  public:
    /// How many catalog rows one batched packet carries. A full catalog reaches
    /// a joining peer as a run of these, so one oversized packet never stalls
    /// the reliable channel while every smaller join waits behind it.

    /// Encodes one room snapshot into `packet`, appending after any bytes
    /// already there. Every string is carried at its stored length, so a quiet
    /// room ships a small fraction of the old fixed layout.
    /// @param room The room snapshot to append.
    /// @param packet Receives the encoded fields.
    /// @throws std::exception When allocation fails.
    /// @throws std::length_error When one text field exceeds its two-byte
    /// length prefix, which would otherwise misalign the packet.
    static void encode_room_state(const message_room_state &room,
                                  std::vector<std::uint8_t> &packet);

    /// Reads one room snapshot. `room` stays untouched unless the whole packet
    /// is well formed; a truncated or over-capacity packet is refused, and a
    /// room with no players field decodes to an empty snapshot.
    static bool decode_room_state(engine::core::const_byte_span packet,
                                  message_room_state &room);

    /// Encodes up to `catalog_batch_limit` catalog rows as one batch packet.
    /// @throws std::length_error when a row's path exceeds its two-byte length
    /// prefix.
    /// @throws std::bad_alloc when the packet grows.
    static void
    encode_catalog_batch(std::span<const message_catalog_entry> entries,
                         std::vector<std::uint8_t> &packet);

    /// Reads one catalog batch into `entries`, replacing them; a refused packet
    /// leaves `entries` empty. A packet naming more rows than one batch may
    /// carry is refused whole.
    static bool
    decode_catalog_batch(engine::core::const_byte_span packet,
                         std::vector<message_catalog_entry> &entries);

    /// Encodes the room's open scene cooldowns as one packet, replacing the
    /// per-scene stream a broadcast used to send.
    /// @throws std::length_error when the batch body exceeds its two-byte
    /// length prefix.
    /// @throws std::bad_alloc when the packet grows.
    static void
    encode_cooldown_batch(std::span<const message_cooldown> cooldowns,
                          std::vector<std::uint8_t> &packet);

    /// Reads one cooldown batch into `cooldowns`, replacing them; a refused
    /// packet leaves `cooldowns` empty. A packet naming more scenes than the
    /// room can hold is refused whole.
    static bool decode_cooldown_batch(engine::core::const_byte_span packet,
                                      std::vector<message_cooldown> &cooldowns);

    /// Packs one full or pending item list: the header followed by one fixed
    /// record per item, with the header's count set to `records.size()`.
    /// @throws std::length_error when `records` exceeds `item::max_items`.
    /// @throws std::bad_alloc when the packet grows.
    static void encode_item_list(const message_item_list &header,
                                 std::span<const message_item_record> records,
                                 std::vector<std::uint8_t> &packet);

    /// Reads one item list, refusing a count above `item::max_items`, a short
    /// packet or a record whose fields are outside protocol bounds. On refusal
    /// `header` stays untouched and `records` is empty.
    /// @throws std::bad_alloc when growing `records`.
    static bool decode_item_list(engine::core::const_byte_span packet,
                                 message_item_list &header,
                                 std::vector<message_item_record> &records);

  private:
    /// The tag-length-value writer, reader and field codec these packets share;
    /// it exists only inside this translation unit.
    struct codec;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_WIRE_H
