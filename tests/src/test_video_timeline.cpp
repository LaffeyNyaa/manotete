#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/video/soundtrack_renderer.h"
#include "manotete/game/video/timeline.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using namespace manotete::game::video;
using manotete::tests::temp_dir;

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

TEST_CASE("export timeline pacing and soundtrack rendering",
          "[video_timeline]") {
    const temp_dir temp;
    const std::string &directory = temp.path();
    const std::atomic<bool> run{false};
    audio_result result;
    const std::atomic<bool> cancel{true};

    SECTION("a silent line holds for five seconds") {
        const export_timeline timeline = build_export_timeline(
            make_plan(30, {make_line("a"), make_line("")}), {0.0, 0.0});

        REQUIRE(timeline.lines.at(1).start_frame == 150);
    }

    SECTION("a typed line waits for its reveal before the silent delay") {
        const export_timeline timeline = build_export_timeline(
            make_plan(30, {make_line(std::string(64, 'a')), make_line("")}),
            {0.0, 0.0});

        REQUIRE(timeline.lines.at(1).start_frame == 209);
    }

    SECTION("a scene change adds the twenty-two frame fade") {
        const export_timeline same = build_export_timeline(
            make_plan(30, {make_line(""), make_line("", 0)}), {0.0, 0.0});

        const export_timeline changed = build_export_timeline(
            make_plan(30, {make_line(""), make_line("", 1)}), {0.0, 0.0});

        REQUIRE(same.lines.at(1).start_frame == 150);
        REQUIRE(changed.lines.at(1).start_frame == 171);
    }

    SECTION("multi-line continuity keeps the running clock") {
        const export_timeline timeline = build_export_timeline(
            make_plan(30,
                      {
                          make_voice_line("a.ogg"),
                          make_line("abc"),
                          make_voice_line("b.ogg", std::string(200, 'b'), 1),
                      }),
            {1.234, 0.0, 2.5});

        REQUIRE(timeline.lines.at(1).start_frame == 39);
        REQUIRE(timeline.lines.at(2).start_frame == 212);
        REQUIRE(timeline.frame_count == 400);
    }

    SECTION("one pcm frame per video frame") {
        export_plan plan = make_plan(30, {make_line("")});
        plan.pcm_path = directory + "/soundtrack.pcm";
        soundtrack_renderer::render(plan, result, run);
        REQUIRE(result.ok);
        std::error_code error;

        const auto bytes = std::filesystem::file_size(
            manotete::engine::platform::file::file_io::native_path(
                plan.pcm_path),
            error);

        REQUIRE(bytes == static_cast<std::size_t>(150U) * 1600U * 2U *
                             sizeof(std::int16_t));
    }

    SECTION("a cancelled render writes nothing") {
        export_plan plan = make_plan(30, {});
        plan.pcm_path = directory + "/cancelled.pcm";
        soundtrack_renderer::render(plan, result, cancel);
        REQUIRE_FALSE(result.ok);
        REQUIRE(result.cancelled);

        REQUIRE_FALSE(std::filesystem::exists(
            manotete::engine::platform::file::file_io::native_path(
                plan.pcm_path)));
    }

    SECTION("a frame rate dividing no whole frame is refused") {
        export_plan plan = make_plan(29, {});
        plan.pcm_path = directory + "/unsupported.pcm";
        soundtrack_renderer::render(plan, result, run);
        REQUIRE_FALSE(result.ok);
        REQUIRE_FALSE(result.cancelled);
        REQUIRE(result.error == "unsupported export frame rate: 29");
    }
}
