#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/net/protocol.h"
#include "mano/game/net/roles.h"

namespace {

using namespace mano::game::net;

} // namespace

TEST_CASE("protocol constants keep their wire values", "[protocol]") {
    REQUIRE(protocol_version == 16u);
    REQUIRE(max_players == 32);
    REQUIRE(max_roles == 32);
    REQUIRE(history_restore_limit == 32);
    REQUIRE(hash_size == 32);
    REQUIRE(hash_hex_size == 65);
    REQUIRE(chunk_size == 16384);
    REQUIRE(max_parallel_transfers == 4);
    REQUIRE(name_capacity == 64);
    REQUIRE(game_version_capacity == 32);
    REQUIRE(id_capacity == 64);
    REQUIRE(rel_capacity == 512);
    REQUIRE(chat_capacity == 512);
    REQUIRE(password_capacity == 64);
    REQUIRE(reason_capacity == 128);
    REQUIRE(max_scenes == 128);
}

TEST_CASE("message types keep their wire identifiers", "[protocol]") {
    REQUIRE(msg::Hello == static_cast<msg>(1));
    REQUIRE(msg::Welcome == static_cast<msg>(2));
    REQUIRE(msg::Reject == static_cast<msg>(3));
    REQUIRE(msg::RoomState == static_cast<msg>(4));
    REQUIRE(msg::CatalogEntry == static_cast<msg>(5));
    REQUIRE(msg::CatalogEnd == static_cast<msg>(6));
    REQUIRE(msg::CatalogRemove == static_cast<msg>(7));
    REQUIRE(msg::UploadOffer == static_cast<msg>(8));
    REQUIRE(msg::UploadEnd == static_cast<msg>(9));
    REQUIRE(msg::UploadRequest == static_cast<msg>(10));
    REQUIRE(msg::UploadDone == static_cast<msg>(11));
    REQUIRE(msg::ResourceNeed == static_cast<msg>(12));
    REQUIRE(msg::ResourcePart == static_cast<msg>(13));
    REQUIRE(msg::ResourceReady == static_cast<msg>(14));
    REQUIRE(msg::CatalogState == static_cast<msg>(15));
    REQUIRE(msg::Enter == static_cast<msg>(16));
    REQUIRE(msg::Ready == static_cast<msg>(17));
    REQUIRE(msg::EnterAccepted == static_cast<msg>(18));
    REQUIRE(msg::Chat == static_cast<msg>(19));
    REQUIRE(msg::Voice == static_cast<msg>(20));
    REQUIRE(msg::Cooldown == static_cast<msg>(21));
    REQUIRE(msg::Move == static_cast<msg>(22));
    REQUIRE(msg::Teleport == static_cast<msg>(23));
    REQUIRE(msg::Stand == static_cast<msg>(24));
    REQUIRE(msg::Expression == static_cast<msg>(25));
    REQUIRE(msg::AdminLogin == static_cast<msg>(26));
    REQUIRE(msg::AdminResult == static_cast<msg>(27));
    REQUIRE(msg::Kick == static_cast<msg>(28));
    REQUIRE(msg::Kicked == static_cast<msg>(29));
    REQUIRE(msg::Ping == static_cast<msg>(30));
    REQUIRE(msg::Pong == static_cast<msg>(31));
    REQUIRE(msg::Roles == static_cast<msg>(32));
    REQUIRE(msg::RoleDenied == static_cast<msg>(33));
    REQUIRE(msg::RoleHistory == static_cast<msg>(34));
    REQUIRE(msg::VoiceStatus == static_cast<msg>(35));
    REQUIRE(msg::ChatRejected == static_cast<msg>(36));
    REQUIRE(msg::WaitStatus == static_cast<msg>(37));
    REQUIRE(msg::GlobalMusic == static_cast<msg>(38));
    REQUIRE(msg::Join == static_cast<msg>(39));
    REQUIRE(msg::RoomClosed == static_cast<msg>(40));
}

TEST_CASE("wire enumerations keep their identifiers", "[protocol]") {
    SECTION("accept wait reasons") {
        REQUIRE(accept_wait::None == static_cast<accept_wait>(0));
        REQUIRE(accept_wait::Ready == static_cast<accept_wait>(1));
        REQUIRE(accept_wait::Resources == static_cast<accept_wait>(2));
        REQUIRE(accept_wait::Uploads == static_cast<accept_wait>(3));
        REQUIRE(accept_wait::VoiceRole == static_cast<accept_wait>(4));
        REQUIRE(accept_wait::VoicePrint == static_cast<accept_wait>(5));
    }

    SECTION("voice status phases") {
        REQUIRE(voice_status_phase::Clear ==
                static_cast<voice_status_phase>(0));

        REQUIRE(voice_status_phase::Translating ==
                static_cast<voice_status_phase>(1));

        REQUIRE(voice_status_phase::Synthesizing ==
                static_cast<voice_status_phase>(2));
    }

    SECTION("resource kinds") {
        REQUIRE(resource_kind::CharacterJson == static_cast<resource_kind>(0));

        REQUIRE(resource_kind::CharacterSprite ==
                static_cast<resource_kind>(1));

        REQUIRE(resource_kind::CharacterVoice == static_cast<resource_kind>(2));
        REQUIRE(resource_kind::MapJson == static_cast<resource_kind>(3));
        REQUIRE(resource_kind::MapThumbnail == static_cast<resource_kind>(4));
        REQUIRE(resource_kind::MapScene == static_cast<resource_kind>(5));
        REQUIRE(resource_kind::MapMusic == static_cast<resource_kind>(6));

        REQUIRE(resource_kind::CharacterPresetVoice ==
                static_cast<resource_kind>(7));
    }
}

TEST_CASE("wire structs keep a stable byte layout", "[protocol]") {
    STATIC_REQUIRE(sizeof(message_player) == 224);
    STATIC_REQUIRE(sizeof(message_hello) == 104);
    STATIC_REQUIRE(sizeof(message_claim) == 132);
    STATIC_REQUIRE(sizeof(message_welcome) == 240);
    STATIC_REQUIRE(sizeof(message_reject) == 128);
    STATIC_REQUIRE(sizeof(message_room_closed) == 128);
    STATIC_REQUIRE(sizeof(message_room_state) == 7380);
    STATIC_REQUIRE(sizeof(message_global_music) == 8);
    STATIC_REQUIRE(sizeof(message_catalog_entry) == 556);
    STATIC_REQUIRE(sizeof(message_catalog_end) == 4);
    STATIC_REQUIRE(sizeof(message_catalog_remove) == 4);
    STATIC_REQUIRE(sizeof(message_upload_offer) == 556);
    STATIC_REQUIRE(sizeof(message_upload_end) == 4);
    STATIC_REQUIRE(sizeof(message_upload_request) == 32);
    STATIC_REQUIRE(sizeof(message_upload_done) == 4);
    STATIC_REQUIRE(sizeof(message_resource_need) == 32);
    STATIC_REQUIRE(sizeof(message_resource_part) == 48);
    STATIC_REQUIRE(sizeof(message_resource_ready) == 32);
    STATIC_REQUIRE(sizeof(message_catalog_state) == 4);
    STATIC_REQUIRE(sizeof(message_enter_accepted) == 8);
    STATIC_REQUIRE(sizeof(message_wait_status) == 16);
    STATIC_REQUIRE(sizeof(message_chat) == 524);
    STATIC_REQUIRE(sizeof(message_voice) == 24);
    STATIC_REQUIRE(sizeof(message_voice_status) == 16);
    STATIC_REQUIRE(sizeof(message_chat_rejected) == 8);
    STATIC_REQUIRE(sizeof(message_cooldown) == 8);
    STATIC_REQUIRE(sizeof(message_move) == 4);
    STATIC_REQUIRE(sizeof(message_teleport) == 4);
    STATIC_REQUIRE(sizeof(message_stand) == 4);
    STATIC_REQUIRE(sizeof(message_expression) == 4);
    STATIC_REQUIRE(sizeof(message_admin_login) == 64);
    STATIC_REQUIRE(sizeof(message_admin_result) == 4);
    STATIC_REQUIRE(sizeof(message_kick) == 4);
    STATIC_REQUIRE(sizeof(message_kicked) == 4);
    STATIC_REQUIRE(sizeof(message_ping) == 4);
    STATIC_REQUIRE(sizeof(message_role_entry) == 167);
    STATIC_REQUIRE(sizeof(message_roles) == 5352);
    STATIC_REQUIRE(sizeof(message_role_denied) == 64);
    STATIC_REQUIRE(sizeof(message_history_line) == 584);
    STATIC_REQUIRE(sizeof(message_history) == 8);

    STATIC_REQUIRE(offsetof(message_history_line, bot) ==
                   offsetof(message_history_line, color) + 3);

    STATIC_REQUIRE(offsetof(message_history_line, voiced) ==
                   offsetof(message_history_line, bot) + 1);

    STATIC_REQUIRE(offsetof(message_room_state, voice_fish) ==
                   offsetof(message_room_state, voice_online) + 2);

    STATIC_REQUIRE(offsetof(message_room_state, voice_tone) ==
                   offsetof(message_room_state, voice_fish) + 1);

    STATIC_REQUIRE(offsetof(message_chat, tone) ==
                   offsetof(message_chat, text) + chat_capacity);
}

TEST_CASE("global music uses a fixed ordinal wire message", "[protocol]") {
    REQUIRE(no_music_index == UINT32_MAX);
    REQUIRE(message_min_size(msg::GlobalMusic) == sizeof(message_global_music));

    message_global_music music{};
    music.index = 4;

    std::string bytes(sizeof(music), '\0');
    std::memcpy(bytes.data(), &music, sizeof(music));

    message_global_music decoded{};
    std::memcpy(&decoded, bytes.data(), sizeof(decoded));

    REQUIRE(decoded.index == 4);
    REQUIRE(decoded.reserved == 0);

    message_room_state room{};
    room.global_music_index = no_music_index;
    REQUIRE(room.global_music_index == no_music_index);
}

TEST_CASE("wire text never reads past its own buffer", "[protocol]") {
    char terminated[8] = {'a', 'b', 'c', '\0', '\0', '\0', '\0', '\0'};
    REQUIRE(wire_text(terminated, sizeof(terminated)) == "abc");

    char unterminated[8];
    std::memcpy(unterminated, "12345678", sizeof(unterminated));
    REQUIRE(wire_text(unterminated, sizeof(unterminated)) == "12345678");

    REQUIRE(wire_text(unterminated, 0).empty());
    REQUIRE(wire_text(nullptr, sizeof(unterminated)).empty());
}

TEST_CASE("wire copy truncates and always terminates", "[protocol]") {
    char field[8];

    std::fill(std::begin(field), std::end(field), '\xaa');
    wire_copy(field, sizeof(field), "hi");
    REQUIRE(wire_text(field, sizeof(field)) == "hi");
    REQUIRE(field[3] == static_cast<char>(0xaa));

    std::fill(std::begin(field), std::end(field), '\xaa');
    wire_copy(field, sizeof(field), "1234567");
    REQUIRE(wire_text(field, sizeof(field)) == "1234567");

    std::fill(std::begin(field), std::end(field), '\xaa');
    wire_copy(field, sizeof(field), "1234567890");
    REQUIRE(wire_text(field, sizeof(field)) == "1234567");

    wire_copy(field, 0, "ignored");
    REQUIRE(wire_text(nullptr, 8).empty());
}

TEST_CASE("a hello compares its whole game version", "[protocol]") {
    message_hello hello{};

    wire_copy(hello.game_version, game_version_capacity, "0.1.0");
    REQUIRE(game_version_matches(hello, "0.1.0"));
    REQUIRE_FALSE(game_version_matches(hello, "0.1.0-rc1"));
    REQUIRE_FALSE(game_version_matches(hello, "0.1.1"));
    REQUIRE_FALSE(game_version_matches(hello, "0.1"));

    const std::string oversized(game_version_capacity + 8, '9');
    wire_copy(hello.game_version, game_version_capacity, oversized);
    REQUIRE_FALSE(game_version_matches(hello, oversized));

    REQUIRE(game_version_matches(
        hello, oversized.substr(0, game_version_capacity - 1)));

    std::fill(std::begin(hello.game_version), std::end(hello.game_version),
              'x');

    REQUIRE(
        game_version_matches(hello, std::string(game_version_capacity, 'x')));

    REQUIRE_FALSE(game_version_matches(hello, "x"));
}

TEST_CASE("a playable role encodes into its claim payload", "[protocol]") {
    playable_role role;
    role.id = "char_001";
    role.name = "雪乃";
    role.color = {140, 160, 255};
    role.preview = "C:/users/characters/char_001/smile.webp";
    role.local_index = 4;
    role.resource_owner = 9;
    role.has_local = true;

    const message_claim encoded = claim_of(role);

    REQUIRE(wire_text(encoded.character_id, id_capacity) == "char_001");
    REQUIRE(wire_text(encoded.character_name, name_capacity) == "雪乃");
    REQUIRE(encoded.color[0] == 140);
    REQUIRE(encoded.color[1] == 160);
    REQUIRE(encoded.color[2] == 255);
    REQUIRE_FALSE(claim_empty(encoded));

    std::string bytes(sizeof(message_claim), '\0');
    std::memcpy(bytes.data(), &encoded, sizeof(message_claim));

    message_claim decoded{};
    std::memcpy(&decoded, bytes.data(), sizeof(message_claim));

    REQUIRE(wire_text(decoded.character_id, id_capacity) == "char_001");
    REQUIRE(wire_text(decoded.character_name, name_capacity) == "雪乃");
    REQUIRE(decoded.color[2] == 255);

    const playable_role empty_role;
    const message_claim blank = claim_of(empty_role);

    REQUIRE(claim_empty(blank));
    REQUIRE(wire_text(blank.character_id, id_capacity).empty());
    REQUIRE(wire_text(blank.character_name, name_capacity).empty());

    playable_role oversized;
    oversized.id = std::string(id_capacity + 8, 'a');
    oversized.name = std::string(name_capacity + 8, 'b');

    const message_claim truncated = claim_of(oversized);

    REQUIRE(wire_text(truncated.character_id, id_capacity).size() ==
            id_capacity - 1);

    REQUIRE(wire_text(truncated.character_name, name_capacity).size() ==
            name_capacity - 1);
}

TEST_CASE("every message reports its minimum size", "[protocol]") {
    REQUIRE(message_min_size(msg::Teleport) == sizeof(message_teleport));
    REQUIRE(message_min_size(msg::RoomState) == sizeof(message_room_state));
    REQUIRE(message_min_size(msg::RoomClosed) == sizeof(message_room_closed));

    REQUIRE(message_min_size(msg::ResourceReady) ==
            sizeof(message_resource_ready));

    REQUIRE(message_min_size(msg::Join) == 0);
}

TEST_CASE("a player carries the join flag its room lists by", "[protocol]") {
    message_player player{};
    REQUIRE(player.joined == 0);
    REQUIRE(player.in_game == 0);
    REQUIRE(player.bot == 0);

    player.in_game = 1;

    REQUIRE(player.in_game == 1);
    REQUIRE(player.joined == 0);
}
