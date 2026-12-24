#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback_derive.h"
#include "manotete/game/recording/replay_state.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_recording.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace i18n = manotete::engine::i18n;
namespace net = manotete::game::net;
namespace play = manotete::game::play;
namespace recording = manotete::game::recording;

using manotete::tests::decode_event;
using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::write_file;

recording::replay_source make_source() {
    recording::replay_source source;
    play::scene hall;
    hall.name = "hall";
    hall.image = "hall.webp";

    play::scene roof;
    roof.name = "roof";
    roof.image = "roof.webp";

    source.map.scenes = {hall, roof};
    source.duration_ms = 3000;

    source.events = {
        decode_event(
            R"({"t":500,"k":"chat","speaker":7,"scene":0,"text":"hello"})"),
        decode_event(
            R"({"t":1000,"k":"voice","speaker":7,"scene":0,"utterance":1,)"
            R"("start_ms":1000,"duration_ms":2000,"file":"one.mp3"})"),
        decode_event(R"({"t":2450,"k":"music","index":4})"),
    };

    return source;
}
} // namespace

TEST_CASE("playback workers load a recording and derive its room",
          "[recording][playback]") {
    SECTION("the title bar names the room, the map, or the file") {
        recording::manifest meta;
        meta.name = "Campus-20261218";

        REQUIRE(recording::compose_room_label(meta) == "Campus-20261218");

        meta.map_name = "Campus";
        REQUIRE(recording::compose_room_label(meta) == "Campus");

        meta.room_name = "Campus";
        REQUIRE(recording::compose_room_label(meta) == "Campus");

        meta.room_name = "Night shift";
        REQUIRE(recording::compose_room_label(meta) == "Night shift - Campus");
    }

    SECTION("a journal predates music until one event says otherwise") {
        recording::replay_source source;

        REQUIRE_FALSE(recording::has_music_events(source));

        source.events = {
            decode_event(
                R"({"t":10,"k":"chat","speaker":1,"scene":0,"text":"hi"})"),
        };

        REQUIRE_FALSE(recording::has_music_events(source));

        source.events.push_back(
            decode_event(R"({"t":20,"k":"music","index":0})"));

        REQUIRE(recording::has_music_events(source));
    }

    SECTION("a derivation answers the request it was handed") {
        const auto source =
            std::make_shared<recording::replay_source>(make_source());

        const auto sink = std::make_shared<recording::replay_derive_sink>();

        const recording::derive_request request{
            .serial = 7,
            .camera_scene = 1,
            .voice_synthesis = true,
            .position = {.time_ms = 2600},
        };

        recording::run_derive_job(sink, source, request);

        REQUIRE(sink->results.size() == 1);
        const recording::replay_derive_result &result = *sink->results.front();

        REQUIRE(result.ok);
        REQUIRE_FALSE(result.initial);
        REQUIRE(result.serial == 7);
        REQUIRE(result.time_ms == 2600);
        REQUIRE(result.room.map_loaded);
        REQUIRE(result.room.listener_scene == 1);
        REQUIRE(result.room.global_music_index == 4);
        REQUIRE(result.room.notices.empty());
        REQUIRE(result.voices == std::vector<std::size_t>{1});
        REQUIRE(result.cursor.next_event == 3);
    }

    SECTION("an idle camera keeps the spawn scene") {
        const auto source =
            std::make_shared<recording::replay_source>(make_source());

        const auto sink = std::make_shared<recording::replay_derive_sink>();

        recording::run_derive_job(sink, source, {});

        REQUIRE(sink->results.front()->room.listener_scene == 0);
        REQUIRE(sink->results.front()->cursor.next_event == 0);
    }

    SECTION("a load says which half of the recording failed") {
        const auto sink = std::make_shared<recording::replay_derive_sink>();
        const temp_dir absent;

        recording::run_load_job(sink, absent.path() + "/gone", 0);

        REQUIRE(sink->results.size() == 1);
        REQUIRE(sink->results.front()->initial);
        REQUIRE_FALSE(sink->results.front()->ok);

        REQUIRE(sink->results.front()->error ==
                localized(i18n::key::recordingErrorOpen));

        const temp_dir corrupt;
        write_file(corrupt.path() + "/manifest.json", "not json at all");
        recording::run_load_job(sink, corrupt.path(), 0);

        REQUIRE(sink->results.size() == 2);

        REQUIRE(sink->results.back()->error ==
                localized(i18n::key::recordingErrorCorrupt));

        const temp_dir future;

        write_file(future.path() + "/manifest.json",
                   R"({"format_version":99,"protocol_version":1})");

        recording::run_load_job(sink, future.path(), 0);

        REQUIRE(sink->results.back()->error ==
                localized(i18n::key::recordingErrorVersion));
    }

    SECTION("a manifest that reads alone is not yet a recording") {
        const temp_dir temp;
        const auto sink = std::make_shared<recording::replay_derive_sink>();
        std::string error;
        recording::manifest meta;
        meta.name = "run";
        // An unsupported version is refused before the journal is looked at, so
        // leaving these at zero would report a version error, not a void.
        meta.format_version = recording::format_version;
        meta.protocol_version = net::protocol_version;

        REQUIRE(
            recording::manifest_io::write_manifest(temp.path(), meta, error));

        recording::run_load_job(sink, temp.path(), 0);

        REQUIRE(sink->results.size() == 1);
        REQUIRE_FALSE(sink->results.front()->ok);

        REQUIRE(sink->results.front()->error ==
                localized(i18n::key::recordingErrorCorrupt));

        REQUIRE_FALSE(sink->results.front()->detail.empty());
    }
}
