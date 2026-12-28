#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/wire_writer.h"

namespace {
using namespace manotete::game::net;
} // namespace

TEST_CASE("the wire format keeps its values, sizes and field lengths",
          "[protocol]") {
    SECTION("protocol constants keep their wire values") {
        const std::array<unsigned, 16> values{
            protocol_version, max_players,
            max_roles,        history_restore_limit,
            hash_size,        hash_hex_size,
            chunk_size,       max_parallel_transfers,
            name_capacity,    game_version_capacity,
            id_capacity,      rel_capacity,
            chat_capacity,    password_capacity,
            reason_capacity,  max_scenes,
        };

        const std::array<unsigned, 16> expected{
            20U, 32, 32, 32,  32,  65, 16384, 4,
            64,  32, 64, 512, 512, 64, 128,   128,
        };

        REQUIRE(values == expected);
    }

    SECTION("identifiers and enumerations keep their wire values") {
        REQUIRE(msg::Hello == static_cast<msg>(1));
        REQUIRE(msg::Chat == static_cast<msg>(19));
        REQUIRE(msg::Broadcast == static_cast<msg>(48));
        REQUIRE(msg::QueryReply == static_cast<msg>(52));
        REQUIRE(msg::ScriptAdd == static_cast<msg>(53));
        REQUIRE(msg::ScriptResult == static_cast<msg>(58));
        REQUIRE(msg::ItemListRequest == static_cast<msg>(59));
        REQUIRE(msg::ItemCreate == static_cast<msg>(60));
        REQUIRE(msg::ItemUpdate == static_cast<msg>(61));
        REQUIRE(msg::ItemDelete == static_cast<msg>(62));
        REQUIRE(msg::ItemAction == static_cast<msg>(63));
        REQUIRE(msg::ItemSyncConfirm == static_cast<msg>(64));
        REQUIRE(msg::ItemList == static_cast<msg>(65));
        REQUIRE(msg::ItemPending == static_cast<msg>(66));
        REQUIRE(msg::ItemResult == static_cast<msg>(67));
        REQUIRE(msg::ItemEvent == static_cast<msg>(68));
        REQUIRE(msg_count == 69);
        REQUIRE(accept_wait::VoicePrint == static_cast<accept_wait>(5));

        REQUIRE(voice_status_phase::Synthesizing ==
                static_cast<voice_status_phase>(2));

        REQUIRE(resource_kind::ScriptVoice == static_cast<resource_kind>(9));

        REQUIRE(resource_kind::ScriptSnapshot ==
                static_cast<resource_kind>(10));

        REQUIRE(resource_kind::ItemImage == static_cast<resource_kind>(11));

        REQUIRE(msg_from_wire(static_cast<std::uint32_t>(msg::ScriptResult)) ==
                msg::ScriptResult);

        REQUIRE(msg_from_wire(static_cast<std::uint32_t>(msg::ItemEvent)) ==
                msg::ItemEvent);

        REQUIRE(msg_from_wire(static_cast<std::uint32_t>(msg::ItemEvent) + 1) ==
                msg::Unknown);
    }

    SECTION("structs keep their offsets and their minimum sizes") {
        REQUIRE(offsetof(message_history_line, bot) ==
                offsetof(message_history_line, color) + 3);

        REQUIRE(offsetof(message_history_line, voiced) ==
                offsetof(message_history_line, bot) + 1);

        REQUIRE(offsetof(message_room_state, voice_fish) ==
                offsetof(message_room_state, voice_online) + 2);

        // The three bulk messages are variable packets now: their floor is
        // one minimal TLV field, not a struct size.
        REQUIRE(message_min_size(msg::RoomState) == 3);

        REQUIRE(message_min_size(msg::CatalogEntry) == 3);
        REQUIRE(message_min_size(msg::Cooldown) == 3);

        REQUIRE(offsetof(message_chat, tone) ==
                offsetof(message_chat, text) + chat_capacity);

        REQUIRE(message_min_size(msg::Join) == 0);

        REQUIRE(message_min_size(msg::ScriptAdd) == 576);
        REQUIRE(message_min_size(msg::ScriptRemove) == 64);
        REQUIRE(message_min_size(msg::ScriptPlay) == 72);
        REQUIRE(message_min_size(msg::ScriptStop) == 1);
        REQUIRE(message_min_size(msg::ScriptList) == 2440);
        REQUIRE(message_min_size(msg::ScriptResult) == 68);

        REQUIRE(message_min_size(msg::Hello) == 168);
        REQUIRE(message_min_size(msg::ItemListRequest) == 0);
        REQUIRE(message_min_size(msg::ItemCreate) == 1392);
        REQUIRE(message_min_size(msg::ItemUpdate) == 1392);
        REQUIRE(message_min_size(msg::ItemDelete) == 4);
        REQUIRE(message_min_size(msg::ItemAction) == 12);
        REQUIRE(message_min_size(msg::ItemSyncConfirm) == 8);
        REQUIRE(message_min_size(msg::ItemList) == 16);
        REQUIRE(message_min_size(msg::ItemPending) == 16);
        REQUIRE(message_min_size(msg::ItemResult) == 8);
        REQUIRE(message_min_size(msg::ItemEvent) == 1336);

        REQUIRE(offsetof(message_item_event, item_description) ==
                offsetof(message_item_event, item_name) + 64);

        REQUIRE(sizeof(message_item_list) + (manotete::game::item::max_items *
                                             sizeof(message_item_record)) ==
                max_item_list_bytes);

        REQUIRE(offsetof(message_script_add, snapshot) ==
                offsetof(message_script_add, name) + name_capacity);

        REQUIRE(offsetof(message_script_play, teleport_scene) ==
                offsetof(message_script_play, name) + name_capacity);

        REQUIRE(offsetof(message_script_play, has_teleport) ==
                offsetof(message_script_play, teleport_scene) + 4);

        REQUIRE(message_script_result{}.name.size() == name_capacity);
    }

    SECTION("text and copy helpers stay inside their buffers") {
        std::array<char, 8> terminated{
            'a', 'b', 'c', '\0', '\0', '\0', '\0', '\0',
        };

        REQUIRE(wire_text(terminated) == "abc");
        std::array<char, 8> field{};
        std::memcpy(field.data(), "12345678", field.size());
        REQUIRE(wire_text(field) == "12345678");
        REQUIRE(wire_text(std::span<char>(field.data(), 0)).empty());
        REQUIRE(wire_text(std::span<const char>{}).empty());
        wire_writer{field}.copy("hi");
        REQUIRE(wire_text(field) == "hi");
        wire_writer{field}.copy("1234567890");
        REQUIRE(wire_text(field) == "1234567");

        std::array<char, 8> wide{};

        // A field that cut a multi-byte sequence in half hands every receiver
        // a dangling lead byte to count and bake, so a truncation stops on the
        // boundary the split sequence started on.
        wire_writer{wide}.copy("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");

        REQUIRE(wire_text(wide) == "\xE6\x97\xA5\xE6\x9C\xAC");

        wire_writer{wide}.copy("\xF0\x9F\x98\x80x\xF0\x9F\x98\x81");
        REQUIRE(wire_text(wide) == "\xF0\x9F\x98\x80x");

        wire_writer{wide}.copy("a\xC3\xA9"
                               "b\xC3\xA8"
                               "c\xE2\x80\x94");

        REQUIRE(wire_text(wide) == "a\xC3\xA9"
                                   "b\xC3\xA8"
                                   "c");

        wire_writer{wide}.copy("\xE6\x97\xA5\xE6\x9C\xAC");
        REQUIRE(wire_text(wide) == "\xE6\x97\xA5\xE6\x9C\xAC");
    }

    SECTION("version and field lengths are validated against capacity") {
        message_hello hello{};
        wire_writer{hello.game_version}.copy("0.1.0");
        REQUIRE(game_version_matches(hello, "0.1.0"));
        REQUIRE_FALSE(game_version_matches(hello, "0.1.0-rc1"));
        const std::string oversized(game_version_capacity + 8, '9');
        wire_writer{hello.game_version}.copy(oversized);
        REQUIRE_FALSE(game_version_matches(hello, oversized));
        playable_role role;
        role.id = std::string(id_capacity + 8, 'a');
        role.name = std::string(name_capacity + 8, 'b');
        const message_claim truncated = claim_of(role);

        REQUIRE(wire_text(truncated.character_id).size() == id_capacity - 1);

        REQUIRE(wire_text(truncated.character_name).size() ==
                name_capacity - 1);

        REQUIRE(claim_empty(claim_of(playable_role{})));
    }
}
