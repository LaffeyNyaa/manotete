#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/game/video/timeline.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

using manotete::game::video::audio_result;
using manotete::game::video::build_export_timeline;
using manotete::game::video::export_line;
using manotete::game::video::export_plan;
using manotete::game::video::export_timeline;
using manotete::game::video::render_export_audio;

export_line make_line(std::string text, int script_scene = 0) {
    export_line line;
    line.text = std::move(text);
    line.script_scene = script_scene;
    return line;
}

export_line make_voice_line(std::string voice_path, std::string text = {},

                            int script_scene = 0) {
    export_line line = make_line(std::move(text), script_scene);
    line.voice_path = std::move(voice_path);
    return line;
}

export_plan make_plan(int frame_rate, std::vector<export_line> lines) {
    export_plan plan;
    plan.frame_rate = frame_rate;
    plan.lines = std::move(lines);
    return plan;
}

} // namespace

TEST_CASE("build_export_timeline paces exported lines", "[video_timeline]") {
    SECTION("holds a line for five seconds") {
        const export_plan plan = make_plan(30, {make_line("a"), make_line("")});

        const export_timeline timeline =
            build_export_timeline(plan, {0.0, 0.0});

        REQUIRE(timeline.lines.size() == 2U);
        REQUIRE(timeline.lines[1].start_frame == 150);

        const int gap =
            timeline.lines[1].start_frame - timeline.lines[0].start_frame;

        REQUIRE(gap == 150);

        const export_plan single = make_plan(30, {make_line("")});

        const export_timeline single_timeline =
            build_export_timeline(single, {0.0});

        REQUIRE(single_timeline.frame_count == 150);

        REQUIRE(single_timeline.frame_count ==
                single_timeline.lines.back().start_frame + 150);

        REQUIRE(single_timeline.duration == Catch::Approx(5.0).margin(1e-9));
    }

    SECTION("waits for typing before the silent delay") {
        const export_plan plan =
            make_plan(30, {make_line(std::string(64, 'a')), make_line("")});

        const export_timeline timeline =
            build_export_timeline(plan, {0.0, 0.0});

        REQUIRE(timeline.lines.size() == 2U);
        REQUIRE(timeline.lines[1].start_frame == 209);
    }

    SECTION("waits for a one second voice line") {
        const export_plan plan =
            make_plan(30, {make_voice_line("voice.mp3"), make_line("")});

        const export_timeline timeline =
            build_export_timeline(plan, {1.0, 0.0});

        REQUIRE(timeline.lines.size() == 2U);
        REQUIRE(timeline.lines[0].voice == Catch::Approx(1.0).margin(1e-12));
        REQUIRE(timeline.lines[1].start_frame == 31);
    }

    SECTION("uses the twenty-two frame scene fade") {
        const export_plan same =
            make_plan(30, {make_line(""), make_line("", 0)});

        const export_plan changed =
            make_plan(30, {make_line(""), make_line("", 1)});

        const export_timeline same_timeline =
            build_export_timeline(same, {0.0, 0.0});

        const export_timeline changed_timeline =
            build_export_timeline(changed, {0.0, 0.0});

        const int same_start = same_timeline.lines[1].start_frame;
        const int changed_start = changed_timeline.lines[1].start_frame;

        const int same_gap = same_timeline.lines[1].start_frame -
                             same_timeline.lines[0].start_frame;

        const int changed_gap = changed_timeline.lines[1].start_frame -
                                changed_timeline.lines[0].start_frame;

        REQUIRE(same_start == 150);
        REQUIRE(changed_start == 171);
        REQUIRE(same_gap == 150);
        REQUIRE(changed_gap == 171);
        REQUIRE(changed_start - same_start + 1 == 22);
    }

    SECTION("keeps multi-line continuity") {
        const export_plan plan =

            make_plan(30, {make_voice_line("a.mp3"), make_line("abc"),
                           make_voice_line("b.mp3", std::string(200, 'b'), 1)});

        const export_timeline timeline =
            build_export_timeline(plan, {1.234, 0.0, 2.5});

        REQUIRE(timeline.lines.size() == 3U);
        REQUIRE(timeline.lines[0].start_frame == 0);
        REQUIRE(timeline.lines[1].start_frame == 39);
        REQUIRE(timeline.lines[2].start_frame == 212);
        REQUIRE(timeline.frame_count == 400);
        REQUIRE(timeline.duration == Catch::Approx(400.0 / 30.0).margin(1e-9));
    }
}

TEST_CASE("render_export_audio writes one PCM frame per video frame",
          "[video_timeline][audio]") {
    const std::string directory = manotete::tests::make_temp_dir();
    export_plan plan = make_plan(30, {make_line("")});
    plan.pcm_path = directory + "/soundtrack.pcm";
    audio_result result;
    const std::atomic<bool> cancel{false};

    render_export_audio(plan, result, cancel);
    REQUIRE(result.ok);
    REQUIRE_FALSE(result.cancelled);
    REQUIRE(result.error.empty());
    REQUIRE(result.timeline.frame_count == 150);
    std::error_code error;

    const std::uintmax_t bytes =
        std::filesystem::file_size(plan.pcm_path, error);

    REQUIRE_FALSE(error);
    REQUIRE(bytes == 150U * 1600U * 2U * sizeof(std::int16_t));
    manotete::tests::remove_temp_dir(directory);
}

TEST_CASE("render_export_audio stops before writing when cancelled",
          "[video_timeline][audio]") {
    const std::string directory = manotete::tests::make_temp_dir();
    export_plan plan;
    plan.frame_rate = 30;
    plan.pcm_path = directory + "/cancelled.pcm";
    audio_result result;
    const std::atomic<bool> cancel{true};

    render_export_audio(plan, result, cancel);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.cancelled);
    REQUIRE_FALSE(std::filesystem::exists(plan.pcm_path));
    manotete::tests::remove_temp_dir(directory);
}

TEST_CASE("render_export_audio rejects frame rates that do not divide audio",
          "[video_timeline][audio]") {
    export_plan plan;
    plan.frame_rate = 29;
    plan.pcm_path = "unused.pcm";
    audio_result result;
    const std::atomic<bool> cancel{false};

    render_export_audio(plan, result, cancel);
    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(result.cancelled);
    REQUIRE(result.error == "unsupported export frame rate: 29");
}
