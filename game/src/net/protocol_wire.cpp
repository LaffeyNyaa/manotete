#include "manotete/game/net/protocol_wire.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol.h"

namespace manotete::game::net {
namespace {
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

constexpr std::uint8_t room_flag_voice_synthesis = 1U << 0U;
constexpr std::uint8_t room_flag_voice_translation = 1U << 1U;
constexpr std::uint8_t room_flag_voice_online = 1U << 2U;
constexpr std::uint8_t room_flag_mt_online = 1U << 3U;
constexpr std::uint8_t room_flag_voice_fish = 1U << 4U;
constexpr std::uint8_t room_flag_voice_tone = 1U << 5U;

constexpr std::uint8_t player_flag_in_game = 1U << 0U;
constexpr std::uint8_t player_flag_joined = 1U << 1U;
constexpr std::uint8_t player_flag_synced = 1U << 2U;
constexpr std::uint8_t player_flag_virtual = 1U << 3U;
constexpr std::uint8_t player_flag_observer = 1U << 4U;
constexpr std::uint8_t player_flag_bot = 1U << 5U;

constexpr std::size_t prefix_limit_byte = 255U;
constexpr std::size_t prefix_limit_small = 65535U;

void require_fits(std::size_t size, std::size_t limit, std::string_view what) {
    if (size > limit) {
        throw std::length_error(std::string(what) +
                                " exceeds the length prefix");
    }
}
} // namespace

struct protocol_wire::codec {
    struct packet_writer {
        explicit packet_writer(std::vector<std::uint8_t> &sink)
            : packet(&sink) {}

        void number(std::uint32_t value) const {
            for (std::uint32_t shift = 0U; shift < 32U; shift += 8U) {
                packet->push_back(
                    static_cast<std::uint8_t>((value >> shift) & 0xFFU));
            }
        }

        void signed_number(std::int32_t value) const {
            number(static_cast<std::uint32_t>(value));
        }

        void small(std::uint16_t value) const {
            packet->push_back(static_cast<std::uint8_t>(value & 0xFFU));

            packet->push_back(static_cast<std::uint8_t>(
                (static_cast<std::uint32_t>(value) >> 8U) & 0xFFU));
        }

        void byte(std::uint8_t value) const { packet->push_back(value); }

        void raw(std::span<const std::uint8_t> value) const {
            packet->insert(packet->end(), value.begin(), value.end());
        }

        /// A text inside a record: its length rides ahead of it, because the
        /// record holds several texts back to back.
        /// @param value Borrowed UTF-8 value text.
        /// @throws std::length_error when the text does not fit the one-byte
        /// prefix, since a truncated prefix would misalign the whole record.
        void prefixed(std::string_view value) const {
            require_fits(value.size(), prefix_limit_byte, "prefixed text");
            byte(static_cast<std::uint8_t>(value.size()));
            text(value);
        }

        /// The same for a field too long for a one-byte prefix.
        /// @param value Borrowed UTF-8 value text.
        /// @throws std::length_error when the text does not fit the two-byte
        /// prefix.
        void prefixed_wide(std::string_view value) const {
            require_fits(value.size(), prefix_limit_small, "wide text");
            small(static_cast<std::uint16_t>(value.size()));
            text(value);
        }

        void field(wire_field_tag tag, std::uint8_t value) const {
            push_head(tag, 1U);
            byte(value);
        }

        void field(wire_field_tag tag, std::uint32_t value) const {
            push_head(tag, 4U);
            number(value);
        }

        /// A text field needs no separate prefix: the field length is the
        /// string length.
        /// @param tag Wire field tag identifying the decoded value.
        /// @param value Borrowed UTF-8 value text.
        /// @throws std::length_error when the text does not fit the field's
        /// two-byte length.
        void field(wire_field_tag tag, std::string_view value) const {
            require_fits(value.size(), prefix_limit_small, "text field");
            push_head(tag, static_cast<std::uint16_t>(value.size()));
            text(value);
        }

        /// A composite field's head; the caller writes the body itself between
        /// `open_field` and `close_field`.
        /// @param tag Wire field tag identifying the decoded value.
        /// @return Computed count or index.
        [[nodiscard]] std::size_t open_field(wire_field_tag tag) const {
            const std::size_t length_at = packet->size() + 1U;
            push_head(tag, 0U);
            return length_at;
        }

        struct field_bounds {
            std::size_t length_at;
            std::size_t body_start;
        };

        /// @throws std::length_error when the body does not fit the field's
        /// two-byte length, which would otherwise truncate the prefix and
        /// misalign every field after it.
        void close_field(const field_bounds &field) const {
            const std::size_t body = packet->size() - field.body_start;

            require_fits(body, prefix_limit_small, "composite field");

            const auto length = static_cast<std::uint16_t>(body);

            packet->at(field.length_at) =
                static_cast<std::uint8_t>(length & 0xFFU);

            packet->at(field.length_at + 1U) = static_cast<std::uint8_t>(
                (static_cast<unsigned>(length) >> 8U) & 0xFFU);
        }

        void push_head(wire_field_tag tag, std::uint16_t length) const {
            byte(static_cast<std::uint8_t>(tag));
            small(length);
        }

        void text(std::string_view value) const {
            if (value.empty()) {
                return;
            }

            packet->insert(packet->end(), value.begin(), value.end());
        }

        std::vector<std::uint8_t> *packet;
    };

    /// A cursor over one packet or one field value; a read that would run past
    /// the buffer raises `failed`, and the message is dropped whole on it.
    struct value_reader {
        explicit value_reader(engine::core::const_byte_span bytes)
            : text(engine::core::bytes_text(bytes)) {}

        [[nodiscard]] std::size_t remaining() const { return text.size(); }

        bool byte(std::uint8_t &out) {
            if (remaining() < 1U) {
                return fail();
            }

            out = static_cast<std::uint8_t>(text.front());
            text = text.substr(1);

            return true;
        }

        bool small(std::uint16_t &out) {
            if (remaining() < 2U) {
                return fail();
            }

            out = static_cast<std::uint16_t>(take_le(2));

            return true;
        }

        bool number(std::uint32_t &out) {
            if (remaining() < 4U) {
                return fail();
            }

            out = take_le(4);

            return true;
        }

        bool signed_number(std::int32_t &out) {
            std::uint32_t value = 0U;

            if (!number(value)) {
                return false;
            }

            out = static_cast<std::int32_t>(value);

            return true;
        }

        bool raw(std::size_t count, std::string_view &out) {
            if (remaining() < count) {
                return fail();
            }

            out = take(count);

            return true;
        }

        /// A record's text: a one-byte length, then exactly that many bytes,
        /// then the fixed field's truncating copy.
        /// @param field Field name or wire reader supplying the next value.
        /// @return True when the operation succeeded; false on refusal or
        /// failure.
        bool prefixed(std::span<char> field) {
            std::uint8_t length = 0U;
            std::string_view bytes{};

            if (!byte(length) || !raw(length, bytes)) {
                return false;
            }

            wire_copy(field, bytes);

            return true;
        }

        /// The same behind a two-byte length.
        /// @param field Field name or wire reader supplying the next value.
        /// @return True when the operation succeeded; false on refusal or
        /// failure.
        bool prefixed_wide(std::span<char> field) {
            std::uint16_t length = 0U;
            std::string_view bytes{};

            if (!small(length) || !raw(length, bytes)) {
                return false;
            }

            wire_copy(field, bytes);

            return true;
        }

        /// A field's whole value is one text.
        /// @param field Field name or wire reader supplying the next value.
        /// @return True when the operation succeeded; false on refusal or
        /// failure.
        bool whole(std::span<char> field) {
            std::string_view bytes{};

            if (!raw(remaining(), bytes)) {
                return false;
            }

            wire_copy(field, bytes);

            return true;
        }

        [[nodiscard]] bool failed() const { return failure; }

        bool fail() {
            failure = true;
            return false;
        }

        /// The next `count` bytes, moving the cursor past them. The caller has
        /// already checked `remaining`, so a short buffer is a bug, not a case.
        /// @param count Number of entries or repetitions requested; zero
        /// produces none.
        /// @return Borrowed UTF-8 text valid while the underlying state lives.
        std::string_view take(std::size_t count) {
            const std::string_view field = text.substr(0, count);
            text = text.substr(count);
            return field;
        }

        /// A little-endian integer of `width` bytes off the cursor, so one tag
        /// decodes the same whatever the reader's own word order is.
        /// @param width Width in logical pixels.
        /// @return Computed count or index.
        std::uint32_t take_le(std::size_t width) {
            std::uint32_t value = 0U;
            std::uint32_t shift = 0U;

            for (const char symbol : take(width)) {
                value |= static_cast<std::uint32_t>(
                             static_cast<std::uint8_t>(symbol))
                         << shift;

                shift += 8U;
            }

            return value;
        }

        std::string_view text;
        bool failure = false;
    };

    static bool next_field(value_reader &scan, wire_field_tag &tag,
                           value_reader &value);

    static void write_player(packet_writer &writer,
                             const message_player &player);

    static bool read_player(value_reader &reader, message_player &player);

    static bool read_room_flags(value_reader &value,
                                message_room_state &parsed);

    static bool read_room_players(value_reader &value,
                                  message_room_state &parsed);

    static bool apply_room_field(wire_field_tag tag, value_reader &value,
                                 message_room_state &parsed);

    static bool read_catalog_row(value_reader &value,
                                 message_catalog_entry &entry);

    static bool read_catalog_entries(value_reader &value,
                                     std::vector<message_catalog_entry> &rows);

    static bool read_cooldown_rows(value_reader &value,
                                   std::vector<message_cooldown> &rows);

    template <typename entry>
    static bool
    decode_batch(engine::core::const_byte_span packet, std::vector<entry> &rows,
                 bool (*read_rows)(value_reader &, std::vector<entry> &));
};

/// Reads one TLV field; false means the packet ran out mid-field. Unknown tags
/// are consumed here, so the caller's switch may skip them for free.
/// @param scan Borrowed value_reader supplied by the caller.
/// @param tag Wire field tag identifying the decoded value.
/// @param value Value read from the parsed structure without taking ownership.
/// @return True when the operation succeeded; false on refusal or failure.
bool protocol_wire::codec::next_field(value_reader &scan, wire_field_tag &tag,
                                      value_reader &value) {
    std::uint8_t field_tag = 0U;
    std::uint16_t length = 0U;

    if (!scan.byte(field_tag)) {
        return false;
    }

    if (!scan.small(length)) {
        return false;
    }

    std::string_view bytes{};

    if (!scan.raw(length, bytes)) {
        return false;
    }

    tag = static_cast<wire_field_tag>(field_tag);
    value = value_reader{std::as_bytes(std::span{bytes})};

    return true;
}

void protocol_wire::codec::write_player(packet_writer &writer,
                                        const message_player &player) {
    writer.number(player.id);
    writer.number(player.resource_owner);
    writer.number(player.stand);
    writer.number(player.expression);
    writer.signed_number(player.scene);
    writer.small(player.ping);

    std::uint8_t flags = 0U;

    if (player.in_game != 0U) {
        flags |= player_flag_in_game;
    }

    if (player.joined != 0U) {
        flags |= player_flag_joined;
    }

    if (player.synced != 0U) {
        flags |= player_flag_synced;
    }

    if (player.virtual_role != 0U) {
        flags |= player_flag_virtual;
    }

    if (player.observer != 0U) {
        flags |= player_flag_observer;
    }

    if (player.bot != 0U) {
        flags |= player_flag_bot;
    }

    writer.byte(flags);
    writer.raw({player.color.data(), player.color.size()});
    writer.prefixed(wire_text(player.nickname));
    writer.prefixed(wire_text(player.character_id));
    writer.prefixed(wire_text(player.character_name));
}

bool protocol_wire::codec::read_player(value_reader &reader,
                                       message_player &player) {
    if (!reader.number(player.id)) {
        return false;
    }

    if (!reader.number(player.resource_owner)) {
        return false;
    }

    if (!reader.number(player.stand)) {
        return false;
    }

    if (!reader.number(player.expression)) {
        return false;
    }

    if (!reader.signed_number(player.scene)) {
        return false;
    }

    if (!reader.small(player.ping)) {
        return false;
    }

    std::uint8_t flags = 0U;

    if (!reader.byte(flags)) {
        return false;
    }

    player.in_game = (flags & player_flag_in_game) != 0U ? 1U : 0U;
    player.joined = (flags & player_flag_joined) != 0U ? 1U : 0U;
    player.synced = (flags & player_flag_synced) != 0U ? 1U : 0U;
    player.virtual_role = (flags & player_flag_virtual) != 0U ? 1U : 0U;
    player.observer = (flags & player_flag_observer) != 0U ? 1U : 0U;
    player.bot = (flags & player_flag_bot) != 0U ? 1U : 0U;

    std::string_view color{};

    if (!reader.raw(player.color.size(), color)) {
        return false;
    }

    std::memcpy(player.color.data(), color.data(), color.size());

    if (!reader.prefixed(player.nickname)) {
        return false;
    }

    if (!reader.prefixed(player.character_id)) {
        return false;
    }

    if (!reader.prefixed(player.character_name)) {
        return false;
    }

    return true;
}

void protocol_wire::encode_room_state(const message_room_state &room,
                                      std::vector<std::uint8_t> &packet) {
    codec::packet_writer writer{packet};

    writer.field(wire_field_tag::room_name, wire_text(room.room_name));
    writer.field(wire_field_tag::map_id, wire_text(room.map_id));
    writer.field(wire_field_tag::map_name, wire_text(room.map_name));
    writer.field(wire_field_tag::room_capacity, room.capacity);

    std::uint8_t flags = 0U;

    if (room.voice_synthesis != 0U) {
        flags |= room_flag_voice_synthesis;
    }

    if (room.voice_translation != 0U) {
        flags |= room_flag_voice_translation;
    }

    if (room.voice_online != 0U) {
        flags |= room_flag_voice_online;
    }

    if (room.mt_online != 0U) {
        flags |= room_flag_mt_online;
    }

    if (room.voice_fish != 0U) {
        flags |= room_flag_voice_fish;
    }

    if (room.voice_tone != 0U) {
        flags |= room_flag_voice_tone;
    }

    writer.field(wire_field_tag::room_flags, flags);
    writer.field(wire_field_tag::global_music, room.global_music_index);

    const std::uint32_t count = room.count <= max_players
                                    ? room.count
                                    : static_cast<std::uint32_t>(max_players);

    // The player records land in the packet directly: the field's length is
    // patched afterwards, so an encoded snapshot allocates nothing.
    const std::size_t length_at = writer.open_field(wire_field_tag::players);
    const std::size_t body_start = packet.size();

    writer.small(static_cast<std::uint16_t>(count));

    for (std::uint32_t index = 0U; index < count; ++index) {
        codec::write_player(writer, room.players.at(index));
    }

    writer.close_field({.length_at = length_at, .body_start = body_start});
}

bool protocol_wire::codec::read_room_flags(value_reader &value,
                                           message_room_state &parsed) {
    std::uint8_t flags = 0U;

    if (!value.byte(flags)) {
        return false;
    }

    parsed.voice_synthesis =
        (flags & room_flag_voice_synthesis) != 0U ? 1U : 0U;

    parsed.voice_translation =
        (flags & room_flag_voice_translation) != 0U ? 1U : 0U;

    parsed.voice_online = (flags & room_flag_voice_online) != 0U ? 1U : 0U;

    parsed.mt_online = (flags & room_flag_mt_online) != 0U ? 1U : 0U;
    parsed.voice_fish = (flags & room_flag_voice_fish) != 0U ? 1U : 0U;
    parsed.voice_tone = (flags & room_flag_voice_tone) != 0U ? 1U : 0U;

    return true;
}

bool protocol_wire::codec::read_room_players(value_reader &value,
                                             message_room_state &parsed) {
    std::uint16_t count = 0U;

    if (!value.small(count) || static_cast<std::size_t>(count) > max_players) {
        return false;
    }

    for (std::uint16_t index = 0U; index < count; ++index) {
        if (!codec::read_player(value, parsed.players.at(index))) {
            return false;
        }
    }

    parsed.count = count;

    return true;
}

/// Applies one decoded room field to the parsed state; false fails the whole
/// packet, and an unknown tag is consumed and skipped for free.
/// @param tag Wire field tag identifying the decoded value.
/// @param value Value read from the parsed structure without taking ownership.
/// @param parsed Decoded wire or JSON structure to apply.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool protocol_wire::codec::apply_room_field(wire_field_tag tag,
                                            value_reader &value,
                                            message_room_state &parsed) {
    switch (tag) {
    case wire_field_tag::room_name:
        return value.whole(parsed.room_name);

    case wire_field_tag::map_id:
        return value.whole(parsed.map_id);

    case wire_field_tag::map_name:
        return value.whole(parsed.map_name);

    case wire_field_tag::room_capacity:
        return value.number(parsed.capacity);

    case wire_field_tag::room_flags:
        return codec::read_room_flags(value, parsed);

    case wire_field_tag::global_music:
        return value.number(parsed.global_music_index);

    case wire_field_tag::players:
        return codec::read_room_players(value, parsed);

    default:
        return true;
    }
}

bool protocol_wire::decode_room_state(engine::core::const_byte_span packet,
                                      message_room_state &room) {
    message_room_state parsed{};
    codec::value_reader scan{packet};

    while (scan.remaining() > 0U) {
        wire_field_tag tag = {};
        codec::value_reader value{{}};

        if (!codec::next_field(scan, tag, value) ||
            !codec::apply_room_field(tag, value, parsed)) {
            return false;
        }
    }

    if (scan.failed()) {
        return false;
    }

    room = parsed;

    return true;
}

void protocol_wire::encode_catalog_batch(
    std::span<const message_catalog_entry> entries,
    std::vector<std::uint8_t> &packet) {
    codec::packet_writer writer{packet};

    const std::size_t length_at = writer.open_field(wire_field_tag::batch);
    const std::size_t body_start = packet.size();

    writer.small(static_cast<std::uint16_t>(entries.size()));

    for (const message_catalog_entry &entry : entries) {
        writer.raw({entry.hash.data(), entry.hash.size()});
        writer.number(entry.size);
        writer.number(entry.owner);
        writer.byte(entry.kind);
        writer.byte(entry.available);
        writer.prefixed_wide(wire_text(entry.rel));
    }

    writer.close_field({.length_at = length_at, .body_start = body_start});
}

bool protocol_wire::codec::read_catalog_row(value_reader &value,
                                            message_catalog_entry &entry) {
    std::string_view hash{};

    if (!value.raw(entry.hash.size(), hash)) {
        return false;
    }

    std::memcpy(entry.hash.data(), hash.data(), hash.size());

    if (!value.number(entry.size)) {
        return false;
    }

    if (!value.number(entry.owner)) {
        return false;
    }

    if (!value.byte(entry.kind)) {
        return false;
    }

    if (!value.byte(entry.available)) {
        return false;
    }

    return value.prefixed_wide(entry.rel);
}

bool protocol_wire::codec::read_catalog_entries(
    value_reader &value, std::vector<message_catalog_entry> &rows) {
    std::uint16_t count = 0U;

    if (!value.small(count) ||
        static_cast<std::size_t>(count) > catalog_batch_limit) {
        return false;
    }

    rows.reserve(count);

    for (std::uint16_t index = 0U; index < count; ++index) {
        message_catalog_entry entry{};

        if (!codec::read_catalog_row(value, entry)) {
            return false;
        }

        rows.push_back(entry);
    }

    return true;
}

bool protocol_wire::codec::read_cooldown_rows(
    value_reader &value, std::vector<message_cooldown> &rows) {
    std::uint16_t count = 0U;

    if (!value.small(count) || static_cast<std::size_t>(count) > max_scenes) {
        return false;
    }

    rows.reserve(count);

    for (std::uint16_t index = 0U; index < count; ++index) {
        message_cooldown cooldown{};

        if (!value.signed_number(cooldown.scene) ||
            !value.number(cooldown.remaining_ms)) {
            return false;
        }

        rows.push_back(cooldown);
    }

    return true;
}

/// Walks the outer TLV fields of a batch packet and decodes the one batch
/// field through `read_rows`, so both batch kinds share the skeleton. Rows
/// land in `rows` directly and are left empty when the packet is refused.
/// @throws std::bad_alloc when allocating state or buffers.
template <typename entry>
bool protocol_wire::codec::decode_batch(
    engine::core::const_byte_span packet, std::vector<entry> &rows,
    bool (*read_rows)(value_reader &, std::vector<entry> &)) {
    rows.clear();

    codec::value_reader scan{packet};

    while (scan.remaining() > 0U) {
        wire_field_tag tag = {};
        codec::value_reader value{{}};

        if (!codec::next_field(scan, tag, value)) {
            return false;
        }

        if (tag != wire_field_tag::batch) {
            continue;
        }

        if (!read_rows(value, rows)) {
            rows.clear();
            return false;
        }

        return !rows.empty();
    }

    return false;
}

bool protocol_wire::decode_catalog_batch(
    engine::core::const_byte_span packet,
    std::vector<message_catalog_entry> &entries) {
    return codec::decode_batch(packet, entries, codec::read_catalog_entries);
}

void protocol_wire::encode_cooldown_batch(
    std::span<const message_cooldown> cooldowns,
    std::vector<std::uint8_t> &packet) {
    codec::packet_writer writer{packet};

    const std::size_t length_at = writer.open_field(wire_field_tag::batch);
    const std::size_t body_start = packet.size();

    writer.small(static_cast<std::uint16_t>(cooldowns.size()));

    for (const message_cooldown &cooldown : cooldowns) {
        writer.signed_number(cooldown.scene);
        writer.number(cooldown.remaining_ms);
    }

    writer.close_field({.length_at = length_at, .body_start = body_start});
}

bool protocol_wire::decode_cooldown_batch(
    engine::core::const_byte_span packet,
    std::vector<message_cooldown> &cooldowns) {
    return codec::decode_batch(packet, cooldowns, codec::read_cooldown_rows);
}

void protocol_wire::encode_item_list(
    const message_item_list &header,
    std::span<const message_item_record> records,
    std::vector<std::uint8_t> &packet) {
    if (records.size() > item::max_items) {
        throw std::length_error("item list exceeds the protocol limit");
    }

    message_item_list wire = header;
    wire.count = static_cast<std::uint32_t>(records.size());

    const std::size_t start = packet.size();
    const std::size_t body = records.size() * sizeof(message_item_record);
    packet.resize(start + sizeof(wire) + body);

    const engine::core::byte_span target =
        std::as_writable_bytes(std::span(packet));

    std::memcpy(target.subspan(start, sizeof(wire)).data(), &wire,
                sizeof(wire));

    std::size_t offset = start + sizeof(wire);

    for (const message_item_record &record : records) {
        std::memcpy(target.subspan(offset, sizeof(record)).data(), &record,
                    sizeof(record));

        offset += sizeof(record);
    }
}

bool protocol_wire::decode_item_list(
    engine::core::const_byte_span packet, message_item_list &header,
    std::vector<message_item_record> &records) {
    records.clear();

    if (packet.size() < sizeof(message_item_list)) {
        return false;
    }

    message_item_list wire{};
    std::memcpy(&wire, packet.data(), sizeof(wire));

    if (wire.count > item::max_items) {
        return false;
    }

    const std::size_t body =
        static_cast<std::size_t>(wire.count) * sizeof(message_item_record);

    if (body > packet.size() - sizeof(message_item_list)) {
        return false;
    }

    records.reserve(wire.count);
    std::size_t offset = sizeof(message_item_list);

    for (std::uint32_t index = 0U; index < wire.count; ++index) {
        message_item_record record{};

        std::memcpy(&record, packet.subspan(offset, sizeof(record)).data(),
                    sizeof(record));

        offset += sizeof(record);

        if (!item_record_valid(record)) {
            records.clear();
            return false;
        }

        records.push_back(record);
    }

    header = wire;
    return true;
}
} // namespace manotete::game::net
