#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/media/audio.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/tests/test_recording.h"

namespace {
namespace net = manotete::game::net;
namespace play = manotete::game::play;
namespace recording = manotete::game::recording;

using manotete::engine::media::clip;
using voice_phase = net::voice_status_phase;
using manotete::tests::decode_event;
using recording::voices_at;

recording::replay_source make_source() {
    recording::replay_source source;
    source.duration_ms = 2500;

    source.events = {
        decode_event(
            R"({"t":500,"k":"chat","speaker":7,"scene":0,"text":"hello"})"),
        decode_event(
            R"({"t":1000,"k":"voice","speaker":7,"scene":0,"utterance":1,)"
            R"("start_ms":1000,"duration_ms":2000,"file":"one.mp3"})"),
        decode_event(R"({"t":1750,"k":"music","index":2})"),
        decode_event(R"({"t":2450,"k":"music","index":4})"),
        decode_event(
            R"({"t":2500,"k":"voice","speaker":7,"scene":0,"utterance":2,)"
            R"("start_ms":2500,"duration_ms":700,"file":"one.mp3"})"),
        decode_event(
            R"({"t":2500,"k":"voiceStatus","speaker":7,"scene":1,"phase":1})"),
    };

    return source;
}
} // namespace

TEST_CASE("replay cursors, journal lookups and legacy voice pairing",
          "[recording][replay]") {
    const recording::replay_source source = make_source();

    SECTION("replay advances its cursor as the playhead moves") {
        play::room room = recording::base_room(source, 1);
        recording::replay_cursor cursor;
        REQUIRE(room.observer);
        REQUIRE(room.self_id == 0);
        recording::replay_state::apply_events_up_to(room, source, 600, cursor);
        REQUIRE(cursor.next_event == 1);
        REQUIRE(room.global_music_index == net::no_music_index);
        recording::replay_state::apply_events_up_to(room, source, 1600, cursor);
        REQUIRE(cursor.next_event == 2);
        recording::replay_state::apply_events_up_to(room, source, 2500, cursor);
        REQUIRE(cursor.next_event == 6);
        REQUIRE(room.global_music_index == 4);
        REQUIRE(room.voice_status.speaker == 7);
        REQUIRE(room.voice_status.phase == voice_phase::Translating);
    }

    SECTION("music and voice lookups follow the journal times") {
        REQUIRE(recording::music_index_at(source, 1749) == net::no_music_index);
        REQUIRE(recording::music_index_at(source, 1750) == 2);
        REQUIRE(recording::music_index_at(source, 2449) == 2);
        REQUIRE(recording::music_index_at(source, 2500) == 4);
        REQUIRE(voices_at(source.events, 999).empty());
        REQUIRE(voices_at(source.events, 1000) == std::vector<std::size_t>{1});

        REQUIRE(voices_at(source.events, 2600) ==
                std::vector<std::size_t>{1, 4});

        REQUIRE(voices_at(source.events, 3200).empty());
        REQUIRE(recording::seek_time_ms({-2.0, source.duration_ms}) == 0);
        REQUIRE(recording::seek_time_ms({1.25, source.duration_ms}) == 1250);
        REQUIRE(recording::seek_time_ms({42.0, source.duration_ms}) == 2500);
    }

    SECTION("recorded voice trimming and legacy pairing") {
        clip voice_clip;
        voice_clip.sample_rate = 1000;
        voice_clip.samples.resize(100);

        for (std::size_t index = 0; index < voice_clip.samples.size();
             ++index) {
            voice_clip.samples.at(index) = static_cast<float>(index);
        }

        const clip trimmed = recording::trim_voice(voice_clip, 25);
        REQUIRE(trimmed.sample_rate == 1000);
        REQUIRE(trimmed.samples.size() == 75);
        REQUIRE(trimmed.samples.front() == 25.0F);
        REQUIRE(recording::trim_voice(voice_clip, 100).samples.empty());

        std::vector<recording::event> events{
            decode_event(
                R"({"t":1000,"k":"chat","speaker":7,"scene":0,"text":"hi"})"),
            decode_event(R"({"t":1500,"k":"chat","speaker":7,"scene":0,)"
                         R"("utterance":20,"text":"voiced"})"),
            decode_event(R"({"t":1150,"k":"voice","speaker":7,"scene":0,)"
                         R"("utterance":7,"start_ms":1150,"duration_ms":300,)"
                         R"("file":"one.mp3"})"),
            decode_event(R"({"t":1400,"k":"voice","speaker":7,"scene":0,)"
                         R"("utterance":9,"start_ms":1400,"duration_ms":300,)"
                         R"("file":"one.mp3"})"),
        };

        recording::replay_state::pair_legacy_voice_utterances(events);
        REQUIRE(events.at(0).chat.utterance == 7);
        REQUIRE(events.at(1).chat.utterance == 20);
        REQUIRE(events.at(3).voice.utterance == 9);
    }
}
