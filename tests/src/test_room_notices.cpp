#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <scope_guard.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/wire_writer.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"
#include "manotete/tests/test_i18n.h"

namespace keys = manotete::engine::i18n::key;
using manotete::game::net::wire_writer;
using manotete::game::play::room;

using manotete::game::play::player;
using manotete::game::play::room;
using manotete::tests::message_named;

namespace {
struct member_names {
    std::string_view nickname;
    std::string_view character;
};

player make_player(std::uint32_t id, const member_names &names,
                   std::int32_t scene) {
    player member;
    member.info.id = id;
    member.info.joined = 1;
    member.info.in_game = scene >= 0 ? 1 : 0;
    member.info.scene = scene;

    wire_writer{member.info.nickname}.copy(names.nickname);

    wire_writer{member.info.character_name}.copy(names.character);

    return member;
}

room notice_board() {
    room board;
    board.self_id = 1;
    return board;
}

class notice_fixture {
  public:
    static std::string only_notice(room &board,
                                   const std::vector<player> &previous,
                                   const std::vector<player> &updated) {
        room::emit_room_notices(board,
                                {.previous = previous, .updated = updated}, 0);

        REQUIRE(board.notices.size() == 1);
        return board.notices.front().text;
    }
};
} // namespace

TEST_CASE("room notices name the right entity and voices follow the floors",
          "[play]") {
    // Restores the interface language when the case ends, so a later case never
    // inherits the Chinese table the notice fixtures select.
    const std::string previous_language(
        manotete::engine::i18n::locale::language());

    const auto language = sg::make_scope_guard([&previous_language]() noexcept {
        try {
            manotete::engine::i18n::locale::set_language(previous_language);
        } catch (...) {
            [[maybe_unused]] const std::exception_ptr ignored =
                std::current_exception();
        }
    });

    manotete::engine::i18n::locale::set_language("zh");

    const std::vector<player> self{
        make_player(1, {.nickname = "me", .character = "self"}, 0),
    };

    room board = notice_board();
    const player &me = self.front();

    const std::vector<player> joined{
        me,
        make_player(2, {.nickname = "understudy", .character = ""}, -1),
    };

    const std::vector<player> arrived{
        me,
        make_player(2, {.nickname = "understudy", .character = "Hiro"}, 0),
    };

    const std::vector<player> upstairs{
        me,
        make_player(2, {.nickname = "understudy", .character = "Hiro"}, 1),
    };

    const std::vector<player> elsewhere{
        me,
        make_player(2, {.nickname = "understudy", .character = "Hiro"}, 4),
    };

    SECTION("a joining player is announced by its nickname") {
        REQUIRE(notice_fixture::only_notice(board, self, joined) ==
                message_named(keys::playNoticeConnected, "understudy"));
    }

    SECTION("an arriving character is named, not its player") {
        REQUIRE(notice_fixture::only_notice(board, joined, arrived) ==
                message_named(keys::playNoticeArrived, "Hiro"));
    }

    SECTION("a leaving member is named after its player") {
        REQUIRE(notice_fixture::only_notice(board, arrived, self) ==
                message_named(keys::playNoticeDisconnected, "understudy"));
    }

    SECTION("nothing is announced for a first snapshot or another scene") {
        room::emit_room_notices(board, {.previous = {}, .updated = arrived}, 0);
        REQUIRE(board.notices.empty());

        room::emit_room_notices(board,
                                {.previous = joined, .updated = elsewhere}, 0);

        REQUIRE(board.notices.empty());
    }

    SECTION("a speaker one floor up is imperceptible") {
        board.map.scenes.resize(2);
        board.map.scenes.at(1).position = {0.0F, 3.0F, 0.0F};
        board.players = upstairs;
        room::handle_chat(board, 2, "hello");
        REQUIRE_FALSE(board.dialog_active);
        REQUIRE(board.history.empty());
        REQUIRE(board.notices.empty());
    }

    SECTION("a speaker through a wall on the same floor is heard") {
        board.map.scenes.resize(2);
        board.map.scenes.at(1).position = {2.0F, 0.0F, 0.0F};
        board.players = upstairs;
        room::handle_chat(board, 2, "hello");
        REQUIRE(board.history.size() == 1);
        REQUIRE(board.history.front().distant);
        REQUIRE(board.notices.size() == 1);
    }
}
