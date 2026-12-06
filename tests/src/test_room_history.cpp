#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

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
using mano::game::play::handle_chat;
using mano::game::play::history_line;
using mano::game::play::player;
using mano::game::play::restore_history;
using mano::game::play::room;
using mano::game::recording::apply_events_up_to;
using mano::game::recording::base_room;
using mano::game::recording::event;
using mano::game::recording::event_kind;
using mano::game::recording::replay_cursor;
using mano::game::recording::replay_source;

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
                               bool bot, bool voiced = false,
                               bool preset_voiced = false) {
    message_history_line line{};

    wire_copy(line.name, sizeof(line.name), name);
    wire_copy(line.text, sizeof(line.text), text);

    line.color[0] = color[0];
    line.color[1] = color[1];
    line.color[2] = color[2];
    line.bot = bot ? 1 : 0;
    line.voiced = voiced ? 1 : 0;
    line.preset_voiced = preset_voiced ? 1 : 0;

    return line;
}

} // namespace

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

TEST_CASE("restored history keeps the voice marker without utterance ids",
          "[play]") {
    const std::array<std::uint8_t, 3> color{10, 20, 30};

    SECTION("the same name, marker and voice state merge into one line") {
        const std::array lines{make_line("Hiro", "one", color, true, true),
                               make_line("Hiro", "two", color, true, true)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 1);
        REQUIRE(target.history.front().voiced);
        REQUIRE(target.history.front().utterances.empty());
        REQUIRE(target.history.front().id != 0);
    }

    SECTION("a different voice state splits the run") {
        const std::array lines{make_line("Hiro", "one", color, true, true),
                               make_line("Hiro", "two", color, true, false)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 2);
        REQUIRE(target.history[0].voiced);
        REQUIRE_FALSE(target.history[1].voiced);

        /** A restored line cannot know its utterance ids, so a live line never
            merges its own utterances into the restored text. */
        REQUIRE(target.history[0].utterances.empty());

        REQUIRE(target.history[1].utterances.empty());
    }
}

TEST_CASE("a voiced utterance records its ids only while it keeps the run",
          "[play]") {
    room target;

    target.self_id = 1;

    target.players = {make_player(1, "me", "Self", 0, false),
                      make_player(2, "bot", "Hiro", 0, true)};

    SECTION("consecutive voiced lines merge and keep every utterance") {
        handle_chat(target, 2, "hello", 41);
        handle_chat(target, 2, "again", 42);

        REQUIRE(target.history.size() == 1);

        const history_line &line = target.history.front();

        REQUIRE(line.bot);
        REQUIRE(line.voiced);
        REQUIRE(line.utterances == std::vector<std::uint32_t>{41, 42});

        REQUIRE(line.utterance_texts ==
                std::vector<std::string>{"hello", "again"});

        REQUIRE(line.id != 0);
        REQUIRE(target.dialog_voice);
    }

    SECTION("a change of voice state splits the run") {
        handle_chat(target, 2, "spoken", 7);
        handle_chat(target, 2, "silent");

        REQUIRE(target.history.size() == 2);
        REQUIRE(target.history[0].voiced);
        REQUIRE(target.history[0].utterances == std::vector<std::uint32_t>{7});
        REQUIRE_FALSE(target.history[1].voiced);
        REQUIRE(target.history[1].utterances.empty());
        REQUIRE(target.history[0].id != target.history[1].id);
    }
}

TEST_CASE("a replayed voiced utterance marks the history line", "[play]") {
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
    utterance.chat.utterance = 9;

    source.events = {snapshot, utterance};

    room target = base_room(source);

    replay_cursor cursor;

    apply_events_up_to(target, source, 100, cursor);

    REQUIRE(target.history.size() == 1);
    REQUIRE(target.history.front().voiced);
    REQUIRE(target.history.front().utterances == std::vector<std::uint32_t>{9});

    REQUIRE(target.history.front().utterance_texts ==
            std::vector<std::string>{"hello"});

    REQUIRE(target.dialog_voice);
    REQUIRE(target.dialog_bot);
}

TEST_CASE("restored history keeps the preset voice marker", "[play]") {
    const std::array<std::uint8_t, 3> color{10, 20, 30};

    SECTION("the same preset state merges into one line") {
        const std::array lines{
            make_line("Hiro", "one", color, true, true, true),
            make_line("Hiro", "two", color, true, true, true)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 1);
        REQUIRE(target.history.front().voiced);
        REQUIRE(target.history.front().preset_voiced);
    }

    SECTION("a different preset state splits the run") {
        const std::array lines{
            make_line("Hiro", "one", color, true, true, true),
            make_line("Hiro", "two", color, true, true, false)};

        room target;

        restore_history(target, lines.data(), lines.size());

        REQUIRE(target.history.size() == 2);
        REQUIRE(target.history[0].preset_voiced);
        REQUIRE_FALSE(target.history[1].preset_voiced);
    }
}

TEST_CASE("a preset utterance marks the dialog and history", "[play]") {
    room target;

    target.self_id = 1;

    target.players = {make_player(1, "me", "Self", 0, false),
                      make_player(2, "bot", "Hiro", 0, true)};

    handle_chat(target, 2, "hello", 41, true);

    REQUIRE(target.dialog_active);
    REQUIRE(target.dialog_voice);
    REQUIRE(target.dialog_preset_voiced);

    REQUIRE(target.history.size() == 1);

    const history_line &line = target.history.front();

    REQUIRE(line.preset_voiced);
    REQUIRE(line.voiced);
    REQUIRE(line.utterances == std::vector<std::uint32_t>{41});

    SECTION("an ordinary synthesized line splits the run") {
        handle_chat(target, 2, "again", 42, false);

        REQUIRE(target.history.size() == 2);
        REQUIRE(target.history[0].preset_voiced);
        REQUIRE_FALSE(target.history[1].preset_voiced);
        REQUIRE_FALSE(target.dialog_preset_voiced);
    }
}

TEST_CASE("a replayed preset utterance marks the history line", "[play]") {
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
    utterance.chat.utterance = 9;
    utterance.chat.preset_voiced = true;

    source.events = {snapshot, utterance};

    room target = base_room(source);

    replay_cursor cursor;

    apply_events_up_to(target, source, 100, cursor);

    REQUIRE(target.history.size() == 1);

    const history_line &line = target.history.front();

    REQUIRE(line.voiced);
    REQUIRE(line.preset_voiced);
    REQUIRE(line.utterances == std::vector<std::uint32_t>{9});
    REQUIRE(target.dialog_preset_voiced);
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
