#ifndef MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H
#define MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/video/codec_input_layout.h"
#include "manotete/engine/video/encoder_base.h"

namespace manotete::engine::video {
/// MediaCodec MP4 writer using the shared encoder lifecycle.
class android_encoder final : public encoder_base {
  public:
    /// Reads the stride and slice height the encoder configured for its input
    /// buffers; from Android 12 on a codec may read back padded rows, so
    /// writing a tightly packed frame into the buffer can shift every row.
    static codec_input_layout
    query_codec_input_layout(AMediaCodec *codec, const codec_frame_size &frame);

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
} // namespace manotete::engine::video

#endif // MANOTETE_ENGINE_VIDEO_ANDROID_ENCODER_H
