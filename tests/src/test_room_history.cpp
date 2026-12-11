#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/protocol.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"

namespace {
using manotete::game::net::message_history_line;
using manotete::game::net::wire_copy;
using manotete::game::play::handle_chat;
using manotete::game::play::player;
using manotete::game::play::restore_history;
using manotete::game::play::room;

player make_player(std::uint32_t id, std::string_view character_name,
                   bool bot) {
    player member;
    member.info.id = id;
    member.info.joined = 1;
    member.info.in_game = 1;
    member.info.bot = bot ? 1 : 0;

    wire_copy(member.info.character_name, sizeof(member.info.character_name),
              character_name);

    return member;
}

/** Who spoke one wire history line and what they said. Bundled because a name
    and its text are both string_views a call could trade silently. */
struct line_words {
    std::string_view name;
    std::string_view text;
};

message_history_line make_line(const line_words &words, bool bot,
                               bool voiced = false) {
    message_history_line line{};
    wire_copy(line.name, sizeof(line.name), words.name);
    wire_copy(line.text, sizeof(line.text), words.text);
    line.bot = bot ? 1 : 0;
    line.voiced = voiced ? 1 : 0;
    return line;
}

room restored(const message_history_line *lines, std::size_t count) {
    room target;
    restore_history(target, lines, count);
    return target;
}

room chat_room() {
    room target;
    target.self_id = 1;

    target.players = {make_player(1, "Self", false),
                      make_player(2, "Hiro", true)};

    return target;
}
} // namespace

TEST_CASE("room history merges a run and splits it on a marker change",
          "[play]") {
    SECTION("restored lines sharing a name and marker merge") {
        const std::array lines{make_line({"Hiro", "one"}, true),
                               make_line({"Hiro", "two"}, true)};

        const auto target = restored(lines.data(), lines.size());
        REQUIRE(target.history.size() == 1);
        REQUIRE(target.history.front().bot);
        REQUIRE(target.history.front().text == "one\ntwo");
    }

    SECTION("a different marker or voice state splits the run") {
        const std::array lines{make_line({"Hiro", "one"}, false),
                               make_line({"Hiro", "two"}, true, true)};

        const auto target = restored(lines.data(), lines.size());
        REQUIRE(target.history.size() == 2);
        REQUIRE_FALSE(target.history[0].bot);
        REQUIRE(target.history[1].voiced);
        REQUIRE(target.history[1].utterances.empty());
    }

    SECTION("live voiced utterances merge and keep every id") {
        room target = chat_room();
        handle_chat(target, 2, "hello", 41);
        handle_chat(target, 2, "again", 42);
        REQUIRE(target.history.size() == 1);
        const auto &line = target.history.front();
        REQUIRE(line.bot);
        REQUIRE(line.utterances == std::vector<std::uint32_t>{41, 42});

        REQUIRE(line.utterance_texts ==
                std::vector<std::string>{"hello", "again"});

        REQUIRE(target.dialog_voice);
    }

    SECTION("a voice, speaker or preset change splits the run") {
        room target = chat_room();
        handle_chat(target, 2, "spoken", 7);
        handle_chat(target, 2, "silent");
        REQUIRE(target.history.size() == 2);
        REQUIRE_FALSE(target.history[1].voiced);
        REQUIRE(target.dialog_bot);
        handle_chat(target, 1, "welcome");
        REQUIRE_FALSE(target.dialog_bot);
        handle_chat(target, 2, "again", 42, true);
        REQUIRE(target.dialog_preset_voiced);
        REQUIRE(target.history.back().preset_voiced);
    }
}
