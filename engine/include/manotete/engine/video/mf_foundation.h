#ifndef MANOTETE_ENGINE_VIDEO_MF_FOUNDATION_H
#define MANOTETE_ENGINE_VIDEO_MF_FOUNDATION_H

#include <memory>

namespace manotete::engine::video::video_detail {
/// Process-wide Media Foundation startup and the calling thread's COM
/// apartment, shared by every Windows encoder instance.
class mf_foundation {
  public:
    static mf_foundation &instance();

    mf_foundation(const mf_foundation &) = delete;
    mf_foundation &operator=(const mf_foundation &) = delete;
    mf_foundation(mf_foundation &&) = delete;
    mf_foundation &operator=(mf_foundation &&) = delete;

    /// @return True when the current worker thread has a usable COM apartment.
    [[nodiscard]] static bool com_ready();

    [[nodiscard]] bool ready() const;

  private:
    mf_foundation();
    ~mf_foundation();

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_MF_FOUNDATION_H
