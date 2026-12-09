#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"

namespace {

using namespace manotete::game::net;

}

TEST_CASE("protocol constants keep their wire values", "[protocol]") {
    const std::array<unsigned, 16> actual{
        protocol_version, max_players,
        max_roles,        history_restore_limit,
        hash_size,        hash_hex_size,
        chunk_size,       max_parallel_transfers,
        name_capacity,    game_version_capacity,
        id_capacity,      rel_capacity,
        chat_capacity,    password_capacity,
        reason_capacity,  max_scenes};

    const std::array<unsigned, 16> expected{
        17u, 32, 32, 32, 32, 65, 16384, 4, 64, 32, 64, 512, 512, 64, 128, 128};

    REQUIRE(actual == expected);
}

TEST_CASE("message types keep their wire identifiers", "[protocol]") {
    const std::array<msg, 52> types{msg::Hello,
                                    msg::Welcome,
                                    msg::Reject,
                                    msg::RoomState,
                                    msg::CatalogEntry,
                                    msg::CatalogEnd,
                                    msg::CatalogRemove,
                                    msg::UploadOffer,
                                    msg::UploadEnd,
                                    msg::UploadRequest,
                                    msg::UploadDone,
                                    msg::ResourceNeed,
                                    msg::ResourcePart,
                                    msg::ResourceReady,
                                    msg::CatalogState,
                                    msg::Enter,
                                    msg::Ready,
                                    msg::EnterAccepted,
                                    msg::Chat,
                                    msg::Voice,
                                    msg::Cooldown,
                                    msg::Move,
                                    msg::Teleport,
                                    msg::Stand,
                                    msg::Expression,
                                    msg::AdminLogin,
                                    msg::AdminResult,
                                    msg::Kick,
                                    msg::Kicked,
                                    msg::Ping,
                                    msg::Pong,
                                    msg::Roles,
                                    msg::RoleDenied,
                                    msg::RoleHistory,
                                    msg::VoiceStatus,
                                    msg::ChatRejected,
                                    msg::WaitStatus,
                                    msg::GlobalMusic,
                                    msg::Join,
                                    msg::RoomClosed,
                                    msg::BotAdd,
                                    msg::BotListRequest,
                                    msg::BotHistoryRequest,
                                    msg::BotList,
                                    msg::BotState,
                                    msg::BotEntry,
                                    msg::BotResult,
                                    msg::Broadcast,
                                    msg::ScriptState,
                                    msg::ScriptLine,
                                    msg::Query,
                                    msg::QueryReply};

    for (std::size_t index = 0; index < types.size(); ++index) {
        REQUIRE(types[index] == static_cast<msg>(index + 1));
    }
}

TEST_CASE("wire enumerations keep their identifiers", "[protocol]") {
    SECTION("accept wait reasons") {
        const std::array<accept_wait, 6> reasons{
            accept_wait::None,      accept_wait::Ready,
            accept_wait::Resources, accept_wait::Uploads,
            accept_wait::VoiceRole, accept_wait::VoicePrint};

        for (std::size_t index = 0; index < reasons.size(); ++index) {
            REQUIRE(reasons[index] == static_cast<accept_wait>(index));
        }
    }

    SECTION("voice status phases") {
        const std::array<voice_status_phase, 3> phases{
            voice_status_phase::Clear, voice_status_phase::Translating,
            voice_status_phase::Synthesizing};

        for (std::size_t index = 0; index < phases.size(); ++index) {
            REQUIRE(phases[index] == static_cast<voice_status_phase>(index));
        }
    }

    SECTION("resource kinds") {
        const std::array<resource_kind, 10> kinds{
            resource_kind::CharacterJson,  resource_kind::CharacterSprite,
            resource_kind::CharacterVoice, resource_kind::MapJson,
            resource_kind::MapThumbnail,   resource_kind::MapScene,
            resource_kind::MapMusic,       resource_kind::CharacterPresetVoice,
            resource_kind::ScriptJson,     resource_kind::ScriptVoice};

        for (std::size_t index = 0; index < kinds.size(); ++index) {
            REQUIRE(kinds[index] == static_cast<resource_kind>(index));
        }
    }
}

TEST_CASE("wire structs keep a stable byte layout", "[protocol]") {
    const std::array<std::size_t, 47> sizes{
        sizeof(message_player),         sizeof(message_hello),
        sizeof(message_claim),          sizeof(message_welcome),
        sizeof(message_reject),         sizeof(message_room_closed),
        sizeof(message_room_state),     sizeof(message_global_music),
        sizeof(message_catalog_entry),  sizeof(message_catalog_end),
        sizeof(message_catalog_remove), sizeof(message_upload_offer),
        sizeof(message_upload_end),     sizeof(message_upload_request),
        sizeof(message_upload_done),    sizeof(message_resource_need),
        sizeof(message_resource_part),  sizeof(message_resource_ready),
        sizeof(message_catalog_state),  sizeof(message_enter_accepted),
        sizeof(message_wait_status),    sizeof(message_chat),
        sizeof(message_voice),          sizeof(message_voice_status),
        sizeof(message_chat_rejected),  sizeof(message_cooldown),
        sizeof(message_move),           sizeof(message_teleport),
        sizeof(message_stand),          sizeof(message_expression),
        sizeof(message_admin_login),    sizeof(message_admin_result),
        sizeof(message_kick),           sizeof(message_kicked),
        sizeof(message_ping),           sizeof(message_role_entry),
        sizeof(message_roles),          sizeof(message_role_denied),
        sizeof(message_history_line),   sizeof(message_history),
        sizeof(message_broadcast),      sizeof(message_bot_result),
        sizeof(message_script_actor),   sizeof(message_script_state),
        sizeof(message_script_line),    sizeof(message_query),
        sizeof(message_query_reply)};

    const std::array<std::size_t, 47> expected{
        224,  104, 132, 240, 128, 128, 7380, 8,  556,  4,   4,  556,
        4,    32,  4,   32,  48,  32,  4,    8,  16,   524, 24, 16,
        8,    8,   4,   4,   4,   4,   64,   4,  4,    4,   4,  167,
        5352, 64,  584, 8,   512, 4,   520,  72, 2680, 8,   112};

    REQUIRE(sizes == expected);

    REQUIRE(offsetof(message_history_line, bot) ==
            offsetof(message_history_line, color) + 3);

    REQUIRE(offsetof(message_history_line, voiced) ==
            offsetof(message_history_line, bot) + 1);

    REQUIRE(offsetof(message_room_state, voice_fish) ==
            offsetof(message_room_state, voice_online) + 2);

    REQUIRE(offsetof(message_room_state, voice_tone) ==
            offsetof(message_room_state, voice_fish) + 1);

    REQUIRE(offsetof(message_chat, tone) ==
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

    const message_claim blank = claim_of(playable_role{});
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

    REQUIRE(message_min_size(msg::Broadcast) == sizeof(message_broadcast));

    REQUIRE(message_min_size(msg::ScriptState) == sizeof(message_script_state));

    REQUIRE(message_min_size(msg::ScriptLine) == sizeof(message_script_line));

    REQUIRE(message_min_size(msg::Query) == sizeof(message_query));

    REQUIRE(message_min_size(msg::QueryReply) == sizeof(message_query_reply));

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
