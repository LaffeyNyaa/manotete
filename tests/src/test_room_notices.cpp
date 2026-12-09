#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/tests/test_i18n.h"

namespace keys = manotete::engine::i18n::key;
using manotete::game::net::wire_copy;
using manotete::game::play::emit_room_notices;
using manotete::game::play::handle_chat;
using manotete::game::play::player;
using manotete::game::play::room;
using manotete::tests::message_named;

namespace {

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

room notice_board() {
    manotete::engine::i18n::set_language("zh");

    room board;
    board.self_id = 1;
    return board;
}

std::string only_notice(room &board, const std::vector<player> &previous,
                        const std::vector<player> &updated) {
    emit_room_notices(board, previous, updated, 0);
    REQUIRE(board.notices.size() == 1);
    return board.notices.front().text;
}

} // namespace

TEST_CASE("a player joining the room is announced by its own name", "[play]") {
    room board = notice_board();

    const std::vector<player> previous{make_player(1, "me", "self", 0, true)};

    const std::vector<player> updated{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "", -1, false)};

    REQUIRE(only_notice(board, previous, updated) ==
            message_named(keys::playNoticeConnected, "understudy"));
}

TEST_CASE("a character appearing in the local scene is named, not its player",
          "[play]") {
    room board = notice_board();

    SECTION("arriving from elsewhere") {
        const std::vector<player> previous{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "", -1, false)};

        const std::vector<player> updated{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "Hiro", 0, true)};

        REQUIRE(only_notice(board, previous, updated) ==
                message_named(keys::playNoticeArrived, "Hiro"));
    }

    SECTION("picking a role in place") {
        const std::vector<player> previous{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "", 0, false)};

        const std::vector<player> updated{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "Hiro", 0, true)};

        REQUIRE(only_notice(board, previous, updated) ==
                message_named(keys::playNoticeArrived, "Hiro"));
    }
}

TEST_CASE("a character loaded into another scene raises no notice", "[play]") {
    room board = notice_board();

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
    room board = notice_board();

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
            manotete::engine::i18n::format(keys::playNoticeWentTo, "Hiro",
                                           "Kitchen"));

    REQUIRE(board.notices[1].text ==
            message_named(keys::playNoticeArrived, "Kiang"));
}

TEST_CASE("a member leaving from the local scene is named after its player",
          "[play]") {
    room board = notice_board();

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 0, true)};

    const std::vector<player> updated{make_player(1, "me", "self", 0, true)};

    REQUIRE(only_notice(board, previous, updated) ==
            message_named(keys::playNoticeDisconnected, "understudy"));
}

TEST_CASE("a member leaving from elsewhere is named after itself", "[play]") {
    room board = notice_board();

    const std::vector<player> previous{
        make_player(1, "me", "self", 0, true),
        make_player(2, "understudy", "Hiro", 4, true),
        make_player(3, "latecomer", "", -1, false)};

    const std::vector<player> updated{make_player(1, "me", "self", 0, true)};

    emit_room_notices(board, previous, updated, 0);

    REQUIRE(board.notices.size() == 2);

    REQUIRE(board.notices[0].text ==
            message_named(keys::playNoticeDisconnected, "understudy"));

    REQUIRE(board.notices[1].text ==
            message_named(keys::playNoticeDisconnected, "latecomer"));
}

TEST_CASE("nothing is announced for a first snapshot or an invisible presence",
          "[play]") {
    SECTION("the first snapshot of a room raises no notice") {
        room board = notice_board();

        const std::vector<player> updated{
            make_player(1, "me", "self", 0, true),
            make_player(2, "understudy", "Hiro", 0, true)};

        emit_room_notices(board, {}, updated, 0);

        REQUIRE(board.notices.empty());
    }

    SECTION("observers and unplayed presences raise no notice") {
        room board = notice_board();

        player watcher = make_player(2, "watcher", "", -1, false);
        watcher.info.observer = 1;

        player presence = make_player(0x80000000u, "-", "Hiro", 0, true);
        presence.info.virtual_role = 1;
        presence.info.joined = 0;

        const std::vector<player> previous{
            make_player(1, "me", "self", 0, true)};

        const std::vector<player> updated{make_player(1, "me", "self", 0, true),
                                          watcher, presence};

        emit_room_notices(board, previous, updated, 0);

        REQUIRE(board.notices.empty());
    }
}

TEST_CASE("a voice never carries between floors", "[play]") {
    room board = notice_board();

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
