#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
enum class fade_state {
    None,
    In,
    Out,
};

int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(
                           seconds * static_cast<double>(frame_rate))));
}

int typing_frames(std::size_t codepoints, int frame_rate) {
    return std::max(1,
                    static_cast<int>(std::ceil(static_cast<double>(codepoints) *
                                               static_cast<double>(frame_rate) /
                                               export_typing_speed)));
}
} // namespace

export_timeline
build_export_timeline(const export_plan &plan,
                      const std::vector<double> &voice_seconds) {
    export_timeline timeline;
    timeline.voice_seconds = voice_seconds;
    timeline.lines.reserve(plan.lines.size());

    const int frame_rate = plan.frame_rate > 0 ? plan.frame_rate : 1;
    const double seconds_per_frame = 1.0 / static_cast<double>(frame_rate);

    const std::size_t no_index = std::numeric_limits<std::size_t>::max();

    const int fade_in_frames =
        pacing_frames(export_scene_fade_in_seconds, frame_rate);

    const int fade_out_frames =
        pacing_frames(export_scene_fade_out_seconds, frame_rate);

    const int delay_frames =
        pacing_frames(export_line_delay_seconds, frame_rate);

    fade_state fade = fade_state::None;

    int line_fade_frames = 0;
    int typer_frames = 0;
    int typer_frames_needed = 1;
    int delay_frame_count = 0;
    int voice_frames = 0;
    int frame = 0;

    std::size_t line_index = 0;
    std::size_t typer_line = no_index;
    std::size_t shown_scene = no_index;

    bool shown_valid = false;
    bool played = false;
    bool typer_complete = false;
    bool voice_mode = false;
    bool voice_finished = false;

    while (line_index < plan.lines.size()) {
        if (voice_mode && !voice_finished) {
            if (voice_frames > 0) {
                --voice_frames;
            }

            if (voice_frames <= 0) {
                voice_frames = 0;
                voice_finished = true;
            }
        }

        const export_line &line = plan.lines[line_index];
        const int scene = line.script_scene;

        if (typer_line != line_index) {
            typer_line = line_index;
            typer_frames = 0;
            delay_frame_count = 0;
            voice_frames = 0;
            typer_complete = false;

            typer_frames_needed = typing_frames(
                engine::core::utf8_count(line.text.c_str()), frame_rate);
        }

        if (fade == fade_state::None && shown_valid &&
            std::cmp_not_equal(scene, shown_scene)) {
            fade = fade_state::In;
            line_fade_frames = 0;
        }

        const bool was_fading_in = fade == fade_state::In;

        if (fade == fade_state::In) {
            ++line_fade_frames;

            if (line_fade_frames >= fade_in_frames) {
                fade = fade_state::Out;
                line_fade_frames = 0;
            }
        } else if (fade == fade_state::Out) {
            ++line_fade_frames;

            if (line_fade_frames >= fade_out_frames) {
                fade = fade_state::None;
                line_fade_frames = 0;
            }
        }

        if (was_fading_in && fade == fade_state::Out) {
            shown_valid = true;
            shown_scene = scene;
        }

        const bool fade_active = fade != fade_state::None;

        if (!fade_active) {
            shown_valid = true;
            shown_scene = scene;
        }

        if (fade_active) {
            ++frame;
            continue;
        }

        if (!played) {
            played = true;
            typer_frames = 0;
            delay_frame_count = 0;
            voice_frames = 0;
            typer_complete = false;
            voice_mode = false;
            voice_finished = false;

            double voice = 0.0;

            if (line_index < voice_seconds.size() &&
                std::isfinite(voice_seconds[line_index]) &&
                voice_seconds[line_index] > 0.0) {
                voice = voice_seconds[line_index];
            }

            timeline.lines.push_back(timeline_line{
                .index = line_index,
                .start_frame = frame,
                .start = static_cast<double>(frame) * seconds_per_frame,
                .voice = voice});

            if (voice > 0.0) {
                voice_mode = true;
                voice_frames = pacing_frames(voice, frame_rate);
                voice_finished = voice_frames <= 0;
            }
        }

        ++typer_frames;

        if (typer_frames >= typer_frames_needed) {
            typer_complete = true;
        }

        if (voice_mode) {
            if (!voice_finished || !typer_complete) {
                ++frame;
                continue;
            }

            if (line_index + 1U >= plan.lines.size()) {
                ++frame;
                break;
            }

            ++line_index;
            played = false;
            voice_mode = false;
            voice_finished = false;
            voice_frames = 0;
            ++frame;
            continue;
        }

        if (!typer_complete) {
            ++frame;
            continue;
        }

        ++delay_frame_count;

        if (delay_frame_count >= delay_frames) {
            if (line_index + 1U >= plan.lines.size()) {
                ++frame;
                break;
            }

            ++line_index;
            played = false;
            voice_mode = false;
            voice_finished = false;
            voice_frames = 0;
        }

        ++frame;
    }

    timeline.frame_count = frame;
    timeline.duration = static_cast<double>(frame) * seconds_per_frame;
    return timeline;
}
} // namespace manotete::game::video
