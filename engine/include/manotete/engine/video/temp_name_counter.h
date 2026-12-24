#ifndef MANOTETE_ENGINE_VIDEO_TEMP_NAME_COUNTER_H
#define MANOTETE_ENGINE_VIDEO_TEMP_NAME_COUNTER_H

#include <atomic>
#include <string>

namespace manotete::engine::video::video_detail {
/// Keeps temporary export names unique within one run, because two exports can
/// stamp the same clock tick.
class temp_name_counter {
  public:
    static temp_name_counter &instance();

    temp_name_counter(const temp_name_counter &) = delete;
    temp_name_counter &operator=(const temp_name_counter &) = delete;
    temp_name_counter(temp_name_counter &&) = delete;
    temp_name_counter &operator=(temp_name_counter &&) = delete;
    ~temp_name_counter() = default;

    /// Returns a fresh temporary MP4 path under the preferences directory, or
    /// an empty string when that directory is unavailable.
    /// @return The temporary path, or an empty string.
    /// @throws std::bad_alloc when the path string cannot be allocated.
    std::string make_temp_path();

  private:
    temp_name_counter() = default;

    unsigned next();

    std::atomic<unsigned> counter_{0};
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_TEMP_NAME_COUNTER_H
