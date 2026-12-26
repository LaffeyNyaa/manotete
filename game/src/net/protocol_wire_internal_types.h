#ifndef MANOTETE_GAME_NET_PROTOCOL_WIRE_INTERNAL_TYPES_H
#define MANOTETE_GAME_NET_PROTOCOL_WIRE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::game::net {
/// Every bulk packet is a run of tag-length-value fields: one tag byte, the
/// value's byte count as a little-endian uint16, then the value. A reader that
/// does not know a tag skips it whole, so fields may be added within one
/// protocol version. The enumerators are exactly those wire tag bytes; a
/// separate enum keeps a tag from ever being passed where a length or a value
/// belongs.
enum class wire_field_tag : std::uint8_t {
    /// The seed for a cursor's tag: no field on the wire carries tag 0.
    none = 0,
    room_name = 1,
    map_id = 2,
    map_name = 3,
    room_capacity = 4,
    room_flags = 5,
    global_music = 6,
    players = 7,
    batch = 1,
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_PROTOCOL_WIRE_INTERNAL_TYPES_H
