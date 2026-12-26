#ifndef MANOTETE_GAME_UI_RECORDING_WALL_CLOCK_H
#define MANOTETE_GAME_UI_RECORDING_WALL_CLOCK_H

#include <cstdint>
#include <memory>
#include <string>

namespace manotete::game::ui::detail {
/// The list rows and the detail panel repeat the same handful of stamps every
/// frame, so a finished string waits behind the instant it describes instead of
/// being formatted again.
class recording_wall_clock {
  public:
    /// The one cache shared by the frames that print a stamp.
    /// @return The process-wide cache.
    static recording_wall_clock &instance();

    recording_wall_clock();
    ~recording_wall_clock();
    recording_wall_clock(const recording_wall_clock &) = delete;
    recording_wall_clock &operator=(const recording_wall_clock &) = delete;
    recording_wall_clock(recording_wall_clock &&) = delete;
    recording_wall_clock &operator=(recording_wall_clock &&) = delete;

    /// The local-time text of one instant, formatted once and kept until the
    /// cache fills.
    /// @param epoch_ms Instant in milliseconds since the Unix epoch.
    /// @return The formatted stamp.
    /// @throws std::bad_alloc when allocating state or buffers.
    std::string text(std::int64_t epoch_ms);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_RECORDING_WALL_CLOCK_H
