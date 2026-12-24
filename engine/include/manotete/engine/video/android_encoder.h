#ifndef MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H
#define MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/video/encoder_base.h"

namespace manotete::engine::video::video_detail {
/// MediaCodec MP4 writer using the shared encoder lifecycle.
class android_encoder final : public encoder_base {
  public:
    android_encoder();
    ~android_encoder() override;

    android_encoder(const android_encoder &) = delete;
    android_encoder &operator=(const android_encoder &) = delete;
    android_encoder(android_encoder &&) = delete;
    android_encoder &operator=(android_encoder &&) = delete;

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

#endif // MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H
