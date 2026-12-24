#ifndef MANOTETE_ENGINE_VIDEO_WINDOWS_ENCODER_H
#define MANOTETE_ENGINE_VIDEO_WINDOWS_ENCODER_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include <mfidl.h>
#include <mfreadwrite.h>

#include "manotete/engine/video/encoder_base.h"

namespace manotete::engine::video::video_detail {
/// Media Foundation MP4 writer using the shared encoder lifecycle.
class windows_encoder final : public encoder_base {
  public:
    windows_encoder();
    ~windows_encoder() override;

    windows_encoder(const windows_encoder &) = delete;
    windows_encoder &operator=(const windows_encoder &) = delete;
    windows_encoder(windows_encoder &&) = delete;
    windows_encoder &operator=(windows_encoder &&) = delete;

  protected:
    [[nodiscard]] std::int64_t time_base() const override;

    bool do_open(const encoder::config &settings) override;
    bool do_write_video(const video_frame_request &frame) override;
    bool do_write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool do_finish() override;
    void do_cancel() override;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_WINDOWS_ENCODER_H
