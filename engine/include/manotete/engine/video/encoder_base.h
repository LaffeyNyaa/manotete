#ifndef MANOTETE_ENGINE_VIDEO_ENCODER_BASE_H
#define MANOTETE_ENGINE_VIDEO_ENCODER_BASE_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "manotete/engine/video/encoder.h"
#include "manotete/engine/video/platform_encoder.h"

namespace manotete::engine::video::video_detail {
/// Shared audio format of both platform encoders: 48 kHz stereo 16-bit PCM,
/// fed in chunks of at most this many frames per sample.
inline constexpr int encoder_audio_rate = 48'000;

inline constexpr int encoder_audio_channels = 2;
inline constexpr std::size_t encoder_audio_bytes_per_frame = 4;
inline constexpr std::size_t encoder_audio_chunk_frames = 16'384;

/// One video frame and its presentation timing in the platform's tick base.
struct video_frame_request {
    const std::uint8_t *rgba = nullptr;
    std::int64_t timestamp = 0;
    std::int64_t duration = 0;
};

/// Non-virtual interface for the platform encoders: config validation,
/// timestamps, audio chunking, lifecycle and first-error latching live here so
/// each platform implementation only handles its own codec API.
class encoder_base : public platform_encoder {
  public:
    bool open(const encoder::config &settings) override;
    bool write_video(const std::uint8_t *rgba) override;
    bool write_audio(const std::int16_t *pcm, std::size_t frames) override;
    bool finish() override;
    void cancel() override;
    [[nodiscard]] encoder_error error() const override;

    ~encoder_base() override;

    encoder_base(const encoder_base &) = delete;
    encoder_base &operator=(const encoder_base &) = delete;
    encoder_base(encoder_base &&) = delete;
    encoder_base &operator=(encoder_base &&) = delete;

  protected:
    encoder_base();

    /// @return Ticks per second used by this platform's sample timestamps.
    [[nodiscard]] virtual std::int64_t time_base() const = 0;

    virtual bool do_open(const encoder::config &settings) = 0;
    virtual bool do_write_video(const video_frame_request &frame) = 0;

    virtual bool do_write_audio(const std::int16_t *pcm,
                                std::size_t frames) = 0;

    virtual bool do_finish() = 0;
    virtual void do_cancel() = 0;

    /// Latches the first failure and returns false; later failures do not
    /// overwrite it.
    /// @param failure Error to latch when none is recorded yet.
    /// @return Always false, for use in return statements.
    bool fail(encoder_error failure);

    [[nodiscard]] bool has_video_frames() const;
    [[nodiscard]] bool has_audio_frames() const;
    [[nodiscard]] std::int64_t audio_timestamp() const;
    void advance_audio_frames(std::int64_t frames);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video::video_detail

#endif // MANOTETE_ENGINE_VIDEO_ENCODER_BASE_H
