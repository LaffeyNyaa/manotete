#ifndef MANOTETE_GAME_VIDEO_EXPORT_TIMELINE_WALK_H
#define MANOTETE_GAME_VIDEO_EXPORT_TIMELINE_WALK_H

#include <cstdint>
#include <memory>
#include <vector>

#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
enum class fade_state : std::uint8_t {
    None,
    In,
    Out,
};

enum class walk_step : std::uint8_t {
    Repeat,
    Last,
};

struct export_timeline_walk_config {
    const export_plan *plan = nullptr;
    const std::vector<double> *voice_seconds = nullptr;
    export_timeline *timeline = nullptr;

    int frame_rate = 1;
    double seconds_per_frame = 1.0;
    int fade_in_frames = 0;
    int fade_out_frames = 0;
    int delay_frames = 0;
};

/// The per-frame walk of the line scheduler: every field is the state one frame
/// advances, split so each rule reads on its own.
class export_timeline_walk {
  public:
    /// @param config Plan, output timeline and pacing values for the walk.
    /// @throws std::bad_alloc when the implementation cannot be allocated.
    explicit export_timeline_walk(const export_timeline_walk_config &config);

    ~export_timeline_walk();

    export_timeline_walk(const export_timeline_walk &) = delete;
    export_timeline_walk &operator=(const export_timeline_walk &) = delete;
    export_timeline_walk(export_timeline_walk &&) = delete;
    export_timeline_walk &operator=(export_timeline_walk &&) = delete;

    /// Runs one frame of the scheduler and returns the final frame count.
    /// @return The number of frames the whole plan occupies.
    /// @throws std::bad_alloc when appending a line to the output timeline.
    [[nodiscard]] int run();

    /// @return Seconds per frame derived from the plan's frame rate.
    [[nodiscard]] double seconds_per_frame() const;

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_EXPORT_TIMELINE_WALK_H
