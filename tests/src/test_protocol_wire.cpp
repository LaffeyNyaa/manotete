#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/wire_writer.h"

namespace {
using namespace manotete::game::net;

template <typename buffer_type>
manotete::engine::core::const_byte_span view(const buffer_type &bytes) {
    return std::as_bytes(std::span(bytes));
}

message_player sample_player(std::uint32_t id, std::string_view nickname) {
    message_player player{};
    player.id = id;
    player.resource_owner = id * 2U;
    player.stand = id;
    player.expression = 3U;
    player.scene = -static_cast<std::int32_t>(id);
    player.ping = static_cast<std::uint16_t>(100U + id);
    player.in_game = 1U;
    player.joined = 1U;
    player.synced = id % 2U;
    player.observer = id / 2U;
    player.bot = id == 3U ? 1U : 0U;
    player.color = {10U, 20U, 30U};
    wire_writer{player.nickname}.copy(nickname);
    wire_writer{player.character_id}.copy("chara");
    wire_writer{player.character_name}.copy("Chara Name");

    return player;
}

message_catalog_entry sample_entry(std::uint8_t kind, std::string_view rel) {
    message_catalog_entry entry{};
    entry.hash.fill(static_cast<std::uint8_t>(kind + 1U));
    entry.size = 12345U;
    entry.owner = 7U;
    entry.kind = kind;
    entry.available = 1U;
    wire_writer{entry.rel}.copy(rel);

    return entry;
}

class packet_builder {
  public:
    static void append_unknown(std::vector<std::uint8_t> &packet) {
        packet.insert(packet.end(), {99U, 3U, 0U, 'x', 'y', 'z'});
    }
};
} // namespace

TEST_CASE("bulk packets round-trip through the variable encoding",
          "[protocol]") {
    SECTION("a room snapshot keeps every field and shrinks sharply") {
        message_room_state room{};
        wire_writer{room.room_name}.copy("Test Room");
        wire_writer{room.map_id}.copy("map-7");
        wire_writer{room.map_name}.copy("Downtown");
        room.capacity = 8U;
        room.voice_synthesis = 1U;
        room.voice_online = 1U;
        room.voice_fish = 1U;
        room.global_music_index = 4U;
        room.count = 3U;
        room.players.at(0) = sample_player(1U, "Aki");

        room.players.at(1) =
            sample_player(2U, "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");

        room.players.at(2) = sample_player(3U, "Bot Three");

        std::vector<std::uint8_t> packet;
        protocol_wire::encode_room_state(room, packet);

        INFO("three-player room snapshot: " << packet.size()
                                            << " bytes vs the fixed "
                                            << sizeof(message_room_state));

        REQUIRE(packet.size() < sizeof(message_room_state));

        message_room_state back{};

        REQUIRE(protocol_wire::decode_room_state(view(packet), back));
        REQUIRE(wire_text(back.room_name) == "Test Room");
        REQUIRE(wire_text(back.map_id) == "map-7");
        REQUIRE(back.capacity == 8U);
        REQUIRE(back.voice_synthesis == 1U);
        REQUIRE(back.voice_translation == 0U);
        REQUIRE(back.voice_online == 1U);
        REQUIRE(back.mt_online == 0U);
        REQUIRE(back.voice_fish == 1U);
        REQUIRE(back.global_music_index == 4U);
        REQUIRE(back.count == 3U);
        REQUIRE(back.players.at(1).scene == -2);
        REQUIRE(back.players.at(1).ping == 102U);
        REQUIRE(back.players.at(1).synced == 0U);
        REQUIRE(back.players.at(1).observer == 1U);
        REQUIRE(back.players.at(2).bot == 1U);

        REQUIRE(back.players.at(0).color ==
                std::array<std::uint8_t, 3>{10U, 20U, 30U});

        REQUIRE(wire_text(back.players.at(1).nickname) ==
                "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");

        REQUIRE(wire_text(back.players.at(2).character_name) == "Chara Name");

        packet_builder::append_unknown(packet);

        message_room_state later{};

        REQUIRE(protocol_wire::decode_room_state(view(packet), later));
        REQUIRE(later.count == 3U);
    }

    SECTION("an empty room ships a few dozen bytes") {
        message_room_state room{};
        room.capacity = 8U;

        std::vector<std::uint8_t> packet;
        protocol_wire::encode_room_state(room, packet);

        REQUIRE(packet.size() < 64U);

        message_room_state back{};

        REQUIRE(protocol_wire::decode_room_state(view(packet), back));
        REQUIRE(back.count == 0U);
        REQUIRE(wire_text(back.room_name).empty());

        // The recording format embeds message_room_state verbatim (a recorded
        // snapshot is this POD), so the wire no longer shipping it must not
        // move the layout by a single byte.
        REQUIRE(sizeof(message_room_state) == 7380U);
    }

    SECTION("truncated and over-capacity room packets are refused") {
        message_room_state room{};
        room.count = 2U;
        room.players.at(0) = sample_player(1U, "Aki");
        room.players.at(1) = sample_player(2U, "Bee");

        std::vector<std::uint8_t> packet;
        protocol_wire::encode_room_state(room, packet);

        message_room_state back{};

        REQUIRE_FALSE(protocol_wire::decode_room_state(
            view(std::span<std::uint8_t>(packet).first(packet.size() - 1U)),
            back));

        REQUIRE_FALSE(protocol_wire::decode_room_state(
            view(std::span<std::uint8_t>(packet).first(packet.size() / 2U)),
            back));

        REQUIRE(back.count == 0U);

        const std::vector<std::uint8_t> too_many{7U, 2U, 0U, 33U, 0U};

        REQUIRE_FALSE(protocol_wire::decode_room_state(view(too_many), back));
    }

    SECTION("catalog rows survive a batch unchanged") {
        const std::string long_rel = std::string(300, 'd') + "/file.png";

        const std::array entries{
            sample_entry(2U, "characters/aki/idle.png"),
            sample_entry(9U, long_rel),
        };

        std::vector<std::uint8_t> packet;
        protocol_wire::encode_catalog_batch(entries, packet);

        std::vector<message_catalog_entry> back;

        REQUIRE(protocol_wire::decode_catalog_batch(view(packet), back));
        REQUIRE(back.size() == 2U);
        REQUIRE(back.at(0).hash == entries.at(0).hash);
        REQUIRE(back.at(0).size == entries.at(0).size);
        REQUIRE(back.at(0).owner == entries.at(0).owner);
        REQUIRE(back.at(0).available == entries.at(0).available);
        REQUIRE(wire_text(back.at(0).rel) == "characters/aki/idle.png");
        REQUIRE(wire_text(back.at(1).rel) == long_rel);
        REQUIRE(back.at(1).kind == 9U);

        packet_builder::append_unknown(packet);

        REQUIRE(protocol_wire::decode_catalog_batch(view(packet), back));
        REQUIRE(back.size() == 2U);

        std::vector<message_catalog_entry> untouched;

        const std::vector<std::uint8_t> too_many{1U, 2U, 0U, 65U, 0U};

        REQUIRE_FALSE(
            protocol_wire::decode_catalog_batch(view(too_many), untouched));

        REQUIRE(untouched.empty());
    }

    SECTION("cooldown batches keep negative scenes and refuse floods") {
        const std::array cooldowns{
            message_cooldown{.scene = -1, .remaining_ms = 5000U},
            message_cooldown{.scene = 0, .remaining_ms = 2500U},
            message_cooldown{.scene = 127, .remaining_ms = 0U},
        };

        std::vector<std::uint8_t> packet;
        protocol_wire::encode_cooldown_batch(cooldowns, packet);

        std::vector<message_cooldown> back;

        REQUIRE(protocol_wire::decode_cooldown_batch(view(packet), back));
        REQUIRE(back.size() == cooldowns.size());
        REQUIRE(back.at(0).scene == -1);
        REQUIRE(back.at(0).remaining_ms == 5000U);
        REQUIRE(back.at(1).scene == 0);
        REQUIRE(back.at(1).remaining_ms == 2500U);
        REQUIRE(back.at(2).scene == 127);
        REQUIRE(back.at(2).remaining_ms == 0U);

        std::vector<message_cooldown> untouched;

        const std::vector<std::uint8_t> too_many{1U, 2U, 0U, 129U, 0U};

        REQUIRE_FALSE(
            protocol_wire::decode_cooldown_batch(view(too_many), untouched));

        REQUIRE(untouched.empty());
    }
}
