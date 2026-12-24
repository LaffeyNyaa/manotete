#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/recording/event.h"
#include "manotete/tests/test_recording.h"

namespace {
namespace recording = manotete::game::recording;
namespace tests = manotete::tests;

recording::event round_trip(const recording::event &value) {
    recording::event decoded;
    REQUIRE(recording::event::decode(recording::encode_event(value), decoded));
    return decoded;
}
} // namespace

TEST_CASE("journal script events round trip and unknown kinds skip",
          "[recording][event]") {
    SECTION("a script start round trips") {
        recording::event value;
        value.time_ms = 4200;
        value.kind = recording::event_kind::ScriptState;
        value.script_state.active = true;
        value.script_state.name = "Snowfall";
        value.script_state.total_lines = 12;

        const recording::event decoded = round_trip(value);

        REQUIRE(decoded.kind == recording::event_kind::ScriptState);
        REQUIRE(decoded.time_ms == 4200);
        REQUIRE(decoded.script_state.active);
        REQUIRE(decoded.script_state.name == "Snowfall");
        REQUIRE(decoded.script_state.total_lines == 12);
    }

    SECTION("a script end round trips") {
        recording::event value;
        value.kind = recording::event_kind::ScriptState;
        value.script_state.active = false;

        const recording::event decoded = round_trip(value);

        REQUIRE(decoded.kind == recording::event_kind::ScriptState);
        REQUIRE_FALSE(decoded.script_state.active);
    }

    SECTION("a staged line round trips with actors and echo") {
        recording::event value;
        value.kind = recording::event_kind::ScriptLine;
        value.script_line.line = 3;
        value.script_line.total_lines = 12;
        value.script_line.utterance = 0xC0000001U;
        value.script_line.voiced = true;
        value.script_line.echo = true;
        value.script_line.background = "room-scripts/7/bg.webp";
        value.script_line.name = "Alice";
        value.script_line.color = {10, 200, 30};
        value.script_line.text = "hello there";

        recording::script_actor_event actor;
        actor.sprite = "room-scripts/7/a.webp";
        actor.position = 2;
        actor.humanoid = false;
        value.script_line.actors = {actor};

        const recording::event decoded = round_trip(value);

        REQUIRE(decoded.kind == recording::event_kind::ScriptLine);
        REQUIRE(decoded.script_line.line == 3);
        REQUIRE(decoded.script_line.total_lines == 12);
        REQUIRE(decoded.script_line.utterance == 0xC0000001U);
        REQUIRE(decoded.script_line.voiced);
        REQUIRE_FALSE(decoded.script_line.preset_voiced);
        REQUIRE(decoded.script_line.echo);
        REQUIRE(decoded.script_line.background == "room-scripts/7/bg.webp");
        REQUIRE(decoded.script_line.name == "Alice");

        REQUIRE(decoded.script_line.color ==
                std::array<std::uint8_t, 3>{10, 200, 30});

        REQUIRE(decoded.script_line.text == "hello there");
        REQUIRE(decoded.script_line.actors.size() == 1);

        REQUIRE(decoded.script_line.actors.at(0).sprite ==
                "room-scripts/7/a.webp");

        REQUIRE(decoded.script_line.actors.at(0).position == 2);
        REQUIRE_FALSE(decoded.script_line.actors.at(0).humanoid);
    }

    SECTION("a line with no resolved assets round trips") {
        recording::event value;
        value.kind = recording::event_kind::ScriptLine;
        value.script_line.text = "dark";

        const recording::event decoded = round_trip(value);

        REQUIRE(decoded.script_line.background.empty());
        REQUIRE(decoded.script_line.actors.empty());
        REQUIRE_FALSE(decoded.script_line.echo);
        REQUIRE(decoded.script_line.text == "dark");
    }

    SECTION("a future kind decodes as skippable") {
        const recording::event decoded =
            tests::decode_event(R"({"t":9000,"k":"scriptLineV9"})");

        REQUIRE(decoded.kind == recording::event_kind::Unknown);
        REQUIRE(decoded.time_ms == 9000);
    }
}
