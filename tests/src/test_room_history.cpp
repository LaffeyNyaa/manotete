#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/net/protocol.h"
#include "mano/game/play/presentation.h"
#include "mano/game/play/room.h"
#include "mano/game/recording/replay_state.h"

namespace {

using mano::game::net::message_history_line;
using mano::game::net::message_room_state;
using mano::game::net::wire_copy;
using mano::game::play::apply_room_state;
using mano::game::play::character;
using mano::game::play::handle_chat;
using mano::game::play::history_line;
using mano::game::play::player;
using mano::game::play::restore_history;
using mano::game::play::room;
using mano::game::play::utterance_voiced;
using mano::game::recording::apply_events_up_to;
using mano::game::recording::base_room;
using mano::game::recording::event;
using mano::game::recording::event_kind;
using mano::game::recording::replay_cursor;
using mano::game::recording::replay_source;

/** A character whose imported sample and Fish reference are set independently,
    so each matrix row fills only the source its backend reads. */
character make_character(std::string_view sample, std::string_view reference) {
    character speaker;

    speaker.voice = std::string(sample);
    speaker.fish_audio_voice = std::string(reference);

    return speaker;
}

room make_room(bool synthesis, bool online, bool fish) {
    room target;

    target.voice_synthesis = synthesis;
    target.voice_online = online;
    target.voice_fish = fish;

    return target;
}

player make_player(std::uint32_t id, std::string_view nickname,
                   std::string_view character_name, std::int32_t scene,
                   bool bot) {
    player member;

    member.info.id = id;
    member.info.joined = 1;
    member.info.in_game = 1;
    member.info.scene = scene;
    member.info.bot = bot ? 1 : 0;

    wire_copy(member.info.nickname, sizeof(member.info.nickname), nickname);

    wire_copy(member.info.character_name, sizeof(member.info.character_name),
              character_name);

    return member;
}

message_history_line make_line(std::string_view name, std::string_view text,
                               const std::array<std::uint8_t, 3> &color,
                               bool bot) {
    message_history_line line{};

    wire_copy(line.name, sizeof(line.name), name);
    wire_copy(line.text, sizeof(line.text), text);

    line.color[0] = color[0];
    line.color[1] = color[1];
    line.color[2] = color[2];
    line.bot = bot ? 1 : 0;

    return line;
}

} // namespace

TEST_CASE("an utterance is voiced only when its enabled stage finds a source",
          "[play]") {
    const character silent = make_character("", "");
    const character sampled = make_character("voices/a.mp3", "");
    const character referenced = make_character("", "fish-reference");

    SECTION("synthesis off ignores every source") {
        REQUIRE_FALSE(utterance_voiced(make_room(false, false, false), silent));

        REQUIRE_FALSE(
            utterance_voiced(make_room(false, false, false), sampled));

        REQUIRE_FALSE(
            utterance_voiced(make_room(false, true, true), referenced));
    }

    SECTION("local synthesis needs an imported sample") {
        REQUIRE(utterance_voiced(make_room(true, false, false), sampled));

        REQUIRE_FALSE(utterance_voiced(make_room(true, false, false), silent));

        REQUIRE_FALSE(
            utterance_voiced(make_room(true, false, false), referenced));
    }

    SECTION("an online DashScope stage needs an imported sample") {
        REQUIRE(utterance_voiced(make_room(true, true, false), sampled));

        REQUIRE_FALSE(utterance_voiced(make_room(true, true, false), silent));

        REQUIRE_FALSE(
            utterance_voiced(make_room(true, true, false), referenced));
    }

    SECTION("an online Fish stage needs a reference id") {
        REQUIRE(utterance_voiced(make_room(true, true, true), referenced));

        REQUIRE_FALSE(utterance_voiced(make_room(true, true, true), sampled));

        REQUIRE_FALSE(utterance_voiced(make_room(true, true, true), silent));
    }
}

TEST_CASE("a room snapshot carries the online speech backend flags", "[play]") {
    message_room_state state{};

    state.voice_synthesis = 1;
    state.voice_online = 1;
    state.voice_fish = 1;

    room target;

    apply_room_state(target, state, false);

    REQUIRE(target.voice_online);
    REQUIRE(target.voice_fish);
}

TEST_CASE("restored history keeps a computer player's marker", "[play]") {
    const std::array<std::uint8_t, 3> color{10, 20, 30};

    SECTION("the same name and marker merge into one line") {
        const std::array lines{make_line("Hiro", "one", color, true),
                               make_line("Hiro", "two", color, true)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 1);
        REQUIRE(target.history.front().bot);
        REQUIRE(target.history.front().text == "one\ntwo");
    }

    SECTION("a different marker splits the run") {
        const std::array lines{make_line("Hiro", "one", color, false),
                               make_line("Hiro", "two", color, true)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 2);
        REQUIRE_FALSE(target.history[0].bot);
        REQUIRE(target.history[1].bot);
    }

    SECTION("the marker and color survive the restore") {
        const std::array lines{make_line("Hiro", "hello", color, true)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 1);
        REQUIRE(target.history.front().bot);
        REQUIRE(target.history.front().color == color);
        REQUIRE(target.history.front().text == "hello");
    }
}

TEST_CASE("a computer player's utterance is marked in the dialog and history",
          "[play]") {
    room target;

    target.self_id = 1;

    target.players = {make_player(1, "me", "Self", 0, false),
                      make_player(2, "bot", "Hiro", 0, true)};

    handle_chat(target, 2, "hello");

    REQUIRE(target.dialog_active);
    REQUIRE(target.dialog_bot);
    REQUIRE_FALSE(target.dialog_voice);
    REQUIRE(target.history.size() == 1);
    REQUIRE(target.history.back().bot);
    REQUIRE(target.history.back().text == "hello");
}

TEST_CASE("a person's utterance clears the computer player marker", "[play]") {
    room target;

    target.self_id = 1;

    target.players = {make_player(1, "me", "Self", 0, false),
                      make_player(2, "bot", "Hiro", 0, true)};

    handle_chat(target, 2, "hello");
    handle_chat(target, 1, "welcome");

    REQUIRE(target.dialog_active);
    REQUIRE_FALSE(target.dialog_bot);
    REQUIRE(target.history.size() == 2);
    REQUIRE_FALSE(target.history.back().bot);
    REQUIRE(target.history.back().text == "welcome");
}

TEST_CASE("a replayed utterance keeps the computer player marker",
          "[play][recording]") {
    replay_source source;

    source.map.id = "map";
    source.map.name = "Map";
    source.map.spawn_scene = 0;
    source.map.scenes.emplace_back();
    source.map.scenes.front().name = "Hall";
    source.map.scenes.front().position = {0.0f, 0.0f, 0.0f};

    event snapshot;

    snapshot.time_ms = 0;
    snapshot.kind = event_kind::Room;
    snapshot.room.state.capacity = 4;
    snapshot.room.state.count = 1;

    snapshot.room.state.players[0] =
        make_player(2, "bot", "Hiro", 0, true).info;

    event utterance;

    utterance.time_ms = 10;
    utterance.kind = event_kind::Chat;
    utterance.chat.speaker = 2;
    utterance.chat.text = "hello";

    source.events = {snapshot, utterance};

    room target = base_room(source);

    replay_cursor cursor;

    apply_events_up_to(target, source, 100, cursor);

    REQUIRE(target.history.size() == 1);

    const history_line &line = target.history.front();

    REQUIRE(line.bot);
    REQUIRE(line.text == "hello");
    REQUIRE(target.dialog_bot);
}
