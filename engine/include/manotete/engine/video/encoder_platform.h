#ifndef MANOTETE_ENGINE_VIDEO_ENCODER_PLATFORM_H
#define MANOTETE_ENGINE_VIDEO_ENCODER_PLATFORM_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/video/encoder.h"

namespace manotete::engine::video::video_detail {
/** One platform's MP4 writer behind the public encoder, so the Media
    Foundation and MediaCodec code stays out of the shared source file. */
class platform_encoder {
  public:
    platform_encoder() = default;
    virtual ~platform_encoder() = default;

    platform_encoder(const platform_encoder &) = delete;
    platform_encoder &operator=(const platform_encoder &) = delete;
    platform_encoder(platform_encoder &&) = delete;
    platform_encoder &operator=(platform_encoder &&) = delete;

    virtual bool open(const encoder::config &settings) = 0;
    virtual bool write_video(const std::uint8_t *rgba) = 0;
    virtual bool write_audio(const std::int16_t *pcm, std::size_t frames) = 0;
    virtual bool finish() = 0;
    virtual void cancel() = 0;
    [[nodiscard]] virtual encoder_error error() const = 0;
};

/** Returns nullptr when the platform has no built-in encoder, as on Linux. */
std::unique_ptr<platform_encoder> create_platform_encoder();

/** Whether the platform has a built-in encoder without an external codec
    library; an unsupported device still reports the failure from `open`. */
bool platform_encoder_available();
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_ENCODER_PLATFORM_H
