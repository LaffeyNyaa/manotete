#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/game/net/protocol.h"
#include "mano/game/play/presentation.h"
#include "mano/game/play/room.h"

namespace keys = mano::engine::i18n::key;
using mano::game::net::wire_copy;
using mano::game::play::emit_room_notices;
using mano::game::play::handle_chat;
using mano::game::play::player;
using mano::game::play::room;

namespace {

/** The notice text `emit_room_notices` is expected to queue, built the same way
    so a wrong key or a wrong name still fails the comparison. */
std::string localized(std::string_view message, std::string_view name) {
    std::array<char, mano::game::net::name_capacity + 16> buffer{};

    const std::string text{name};

    const std::string_view format = mano::engine::i18n::tr(message);

    std::snprintf(buffer.data(), buffer.size(), format.data(), text.c_str());

    return std::string(buffer.data());
}

/** Like `localized`, for a notice that names both a character and a scene. */
std::string localized2(std::string_view message, std::string_view a,
                       std::string_view b) {
    std::array<char, mano::game::net::name_capacity * 2 + 16> buffer{};

    const std::string first{a};
    const std::string second{b};

    const std::string_view format = mano::engine::i18n::tr(message);

    std::snprintf(buffer.data(), buffer.size(), format.data(), first.c_str(),
                  second.c_str());

    return std::string(buffer.data());
}

player make_player(std::uint32_t id, std::string_view nickname,
                   std::string_view character, std::int32_t scene,
                   bool in_game) {
    player member;

    member.info.id = id;
    member.info.joined = 1;
    member.info.in_game = in_game ? 1 : 0;
    member.info.scene = scene;

    wire_copy(member.info.nickname, sizeof(member.info.nickname), nickname);

    wire_copy(member.info.character_name, sizeof(member.info.character_name),
              character);

    return member;
}

} // namespace

TEST_CASE("a player joining the room is announced by its own name", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    const std::vector<player> previous{make_player(1, "me", "self", 0, true)};

    const std::vector<player> updated{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "", -1, false)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.size() == 1);

    REQUIRE(board.notices.front().text ==
            localized(keys::playNoticeConnected, "understudy"));
}

TEST_CASE("a character appearing in the local scene is named, not its player",
          "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    SECTION("arriving from elsewhere") {
        const std::vector<player> previous{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "", -1, false)};

        const std::vector<player> updated{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "Hiro", 0, true)};

        emit_room_notices(board, previous, updated, 0);

        REQUIRE(board.notices.size() == 1);

        REQUIRE(board.notices.front().text ==
                localized(keys::playNoticeArrived, "Hiro"));
    }

    SECTION("picking a role in place") {
        const std::vector<player> previous{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "", 0, false)};

        const std::vector<player> updated{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "Hiro", 0, true)};

        emit_room_notices(board, previous, updated, 0);

        REQUIRE(board.notices.size() == 1);

        REQUIRE(board.notices.front().text ==
                localized(keys::playNoticeArrived, "Hiro"));
    }
}

TEST_CASE("a character loaded into another scene raises no notice", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "", -1, false)};

    const std::vector<player> updated{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 4, true)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.empty());
}

TEST_CASE("characters crossing the local scene are announced in order",
          "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;
    board.map.scenes.resize(3);
    board.map.scenes[0].name = "Hall";
    board.map.scenes[1].name = "Kitchen";
    board.map.scenes[2].name = "Garden";

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 0, true),
        make_player(3, "stranger", "Kiang", 2, true)};

    const std::vector<player> updated{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 1, true),
        make_player(3, "stranger", "Kiang", 0, true)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.size() == 2);

    REQUIRE(board.notices[0].text ==
            localized2(keys::playNoticeWentTo, "Hiro", "Kitchen"));

    REQUIRE(board.notices[1].text ==
            localized(keys::playNoticeArrived, "Kiang"));
}

TEST_CASE("a member leaving from the local scene is named after its player",
          "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 0, true)};

    const std::vector<player> updated{make_player(1, "me", "self", 0, true)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.size() == 1);

    REQUIRE(board.notices.front().text ==
            localized(keys::playNoticeDisconnected, "understudy"));
}

TEST_CASE("a member leaving from elsewhere is named after itself", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 4, true),
        make_player(3, "latecomer", "", -1, false)};

    const std::vector<player> updated{make_player(1, "me", "self", 0, true)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.size() == 2);

    REQUIRE(board.notices[0].text ==
            localized(keys::playNoticeDisconnected, "understudy"));

    REQUIRE(board.notices[1].text ==
            localized(keys::playNoticeDisconnected, "latecomer"));
}

TEST_CASE("the first snapshot of a room raises no notice", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    const std::vector<player> updated{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 0, true)};

    emit_room_notices(board, {}, updated, 0);

    REQUIRE(board.notices.empty());
}

TEST_CASE("observers and unplayed presences raise no notice", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;

    player watcher = make_player(2, "watcher", "", -1, false);
    watcher.info.observer = 1;

    player presence = make_player(0x80000000u, "-", "Hiro", 0, true);
    presence.info.virtual_role = 1;
    presence.info.joined = 0;

    const std::vector<player> previous{make_player(1, "me", "self", 0, true)};

    const std::vector<player> updated{make_player(1, "me", "self", 0, true),
                                      watcher, presence};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.empty());
}

TEST_CASE("a voice never carries between floors", "[play]") {
    mano::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;
    board.map.scenes.resize(2);
    board.map.scenes[0].position = {0.0f, 0.0f, 0.0f};

    board.players = {make_player(1, "me", "self", 0, true),
                     make_player(2, "understudy", "Hiro", 1, true)};

    SECTION("a speaker one floor up is imperceptible") {
        board.map.scenes[1].position = {0.0f, 3.0f, 0.0f};

        handle_chat(board, 2, "hello");

        REQUIRE(board.dialog_text.empty());
        REQUIRE_FALSE(board.dialog_active);
        REQUIRE(board.history.empty());
        REQUIRE(board.notices.empty());
    }

    SECTION("a speaker through a wall on the same floor is heard") {
        board.map.scenes[1].position = {2.0f, 0.0f, 0.0f};

        handle_chat(board, 2, "hello");

        REQUIRE(board.dialog_text.empty());
        REQUIRE_FALSE(board.dialog_active);
        REQUIRE(board.history.size() == 1);
        REQUIRE(board.history.front().distant);
        REQUIRE(board.notices.size() == 1);
    }
}
