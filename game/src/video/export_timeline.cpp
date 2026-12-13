#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "manotete/engine/core/utf8.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
constexpr std::size_t no_index = std::numeric_limits<std::size_t>::max();

enum class fade_state : std::uint8_t {
    None,
    In,
    Out,
};

enum class walk_step : std::uint8_t {
    Repeat,
    Last,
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

/** The per-frame walk of the line scheduler: every field is the state one frame
    advances, split so each rule reads on its own. */
struct timeline_walk {
    const export_plan *plan = nullptr;
    const std::vector<double> *voice_seconds = nullptr;
    export_timeline *timeline = nullptr;

    int frame_rate = 1;
    double seconds_per_frame = 1.0;
    int fade_in_frames = 0;
    int fade_out_frames = 0;
    int delay_frames = 0;

    std::size_t line_index = 0;
    std::size_t typer_line = no_index;
    std::size_t shown_scene = no_index;

    fade_state fade = fade_state::None;
    int line_fade_frames = 0;
    int typer_frames = 0;
    int typer_frames_needed = 1;
    int delay_frame_count = 0;
    int voice_frames = 0;
    int frame = 0;

    bool shown_valid = false;
    bool played = false;
    bool typer_complete = false;
    bool voice_mode = false;
    bool voice_finished = false;

    /** Runs one frame of the scheduler and returns the final frame count. */
    int run() {
        while (line_index < plan->lines.size()) {
            tick_voice();

            const int scene = plan->lines.at(line_index).script_scene;

            if (typer_line != line_index) {
                reset_line();
            }

            if (step_fade(scene)) {
                ++frame;
                continue;
            }

            if (!played) {
                begin_line();
            }

            ++typer_frames;

            if (typer_frames >= typer_frames_needed) {
                typer_complete = true;
            }

            if (voice_mode) {
                if (advance_voice_gate() == walk_step::Last) {
                    ++frame;
                    break;
                }

                ++frame;
                continue;
            }

            if (!typer_complete) {
                ++frame;
                continue;
            }

            if (advance_delay_gate() == walk_step::Last) {
                ++frame;
                break;
            }

            ++frame;
        }

        return frame;
    }

  private:
    void tick_voice() {
        if (!voice_mode || voice_finished) {
            return;
        }

        if (voice_frames > 0) {
            --voice_frames;
        }

        if (voice_frames <= 0) {
            voice_frames = 0;
            voice_finished = true;
        }
    }

    void reset_line() {
        const export_line &line = plan->lines.at(line_index);

        typer_line = line_index;
        typer_frames = 0;
        delay_frame_count = 0;
        voice_frames = 0;
        typer_complete = false;

        typer_frames_needed = typing_frames(
            engine::core::utf8_count(line.text.c_str()), frame_rate);
    }

    /** Scene fade bookkeeping; true when the fade still hides the line. */
    bool step_fade(int scene) {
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

        if (fade != fade_state::None) {
            return true;
        }

        shown_valid = true;
        shown_scene = scene;
        return false;
    }

    /** The line's first visible frame: record it and arm its voice. */
    void begin_line() {
        played = true;
        typer_frames = 0;
        delay_frame_count = 0;
        voice_frames = 0;
        typer_complete = false;
        voice_mode = false;
        voice_finished = false;

        double voice = 0.0;

        if (line_index < voice_seconds->size() &&
            std::isfinite(voice_seconds->at(line_index)) &&
            voice_seconds->at(line_index) > 0.0) {
            voice = voice_seconds->at(line_index);
        }

        timeline->lines.push_back(timeline_line{
            .index = line_index,
            .start_frame = frame,
            .start = static_cast<double>(frame) * seconds_per_frame,
            .voice = voice,
        });

        if (voice > 0.0) {
            voice_mode = true;
            voice_frames = pacing_frames(voice, frame_rate);
            voice_finished = voice_frames <= 0;
        }
    }

    /** Voice-driven hold: the line stays until its voice and typing finish. */
    walk_step advance_voice_gate() {
        if (!voice_finished || !typer_complete) {
            return walk_step::Repeat;
        }

        if (line_index + 1u >= plan->lines.size()) {
            return walk_step::Last;
        }

        advance_line();
        return walk_step::Repeat;
    }

    /** Delay hold: the line stays until the reader had its pause. */
    walk_step advance_delay_gate() {
        ++delay_frame_count;

        if (delay_frame_count < delay_frames) {
            return walk_step::Repeat;
        }

        if (line_index + 1u >= plan->lines.size()) {
            return walk_step::Last;
        }

        advance_line();
        return walk_step::Repeat;
    }

    void advance_line() {
        ++line_index;
        played = false;
        voice_mode = false;
        voice_finished = false;
        voice_frames = 0;
    }
};
} // namespace

export_timeline
build_export_timeline(const export_plan &plan,
                      const std::vector<double> &voice_seconds) {
    export_timeline timeline;
    timeline.voice_seconds = voice_seconds;
    timeline.lines.reserve(plan.lines.size());

    const int frame_rate = plan.frame_rate > 0 ? plan.frame_rate : 1;

    timeline_walk walk{
        .plan = &plan,
        .voice_seconds = &voice_seconds,
        .timeline = &timeline,
        .frame_rate = frame_rate,
        .seconds_per_frame = 1.0 / static_cast<double>(frame_rate),
        .fade_in_frames =
            pacing_frames(export_scene_fade_in_seconds, frame_rate),
        .fade_out_frames =
            pacing_frames(export_scene_fade_out_seconds, frame_rate),
        .delay_frames = pacing_frames(export_line_delay_seconds, frame_rate),
    };

    const int frame = walk.run();

    timeline.frame_count = frame;
    timeline.duration = static_cast<double>(frame) * walk.seconds_per_frame;
    return timeline;
}
} // namespace manotete::game::video
