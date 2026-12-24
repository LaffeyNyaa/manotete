#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "manotete/game/video/export_timeline_walk.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
int pacing_frames(double seconds, int frame_rate) {
    return std::max(1, static_cast<int>(std::ceil(
                           seconds * static_cast<double>(frame_rate))));
}
} // namespace

export_timeline
build_export_timeline(const export_plan &plan,
                      const std::vector<double> &voice_seconds) {
    export_timeline timeline;
    timeline.voice_seconds = voice_seconds;
    timeline.lines.reserve(plan.lines.size());

    const int frame_rate = plan.frame_rate > 0 ? plan.frame_rate : 1;

    export_timeline_walk walk{export_timeline_walk_config{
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
    }};

    const int frame = walk.run();

    timeline.frame_count = frame;
    timeline.duration = static_cast<double>(frame) * walk.seconds_per_frame();
    return timeline;
}
} // namespace manotete::game::video
