#ifndef MANOTETE_ENGINE_VIDEO_ENCODER_H
#define MANOTETE_ENGINE_VIDEO_ENCODER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace manotete::engine::video {
/** Whether the platform provides its built-in MP4 encoder; Linux does not
    without an external codec library. */
bool encoder_available();

/** Why the last call failed; the game maps this to localized text. */
enum class encoder_error : std::uint8_t {
    None,
    Unsupported,
    OpenFailed,
    VideoFailed,
    AudioFailed,
    FinishFailed,
};

/** Writes an MP4 with H.264 video and AAC audio through the platform encoder
    (Media Foundation on Windows, MediaCodec on Android). The encoder owns its
    output; `cancel` closes it and removes the partially written file. */
class encoder {
  public:
    struct config {
        /** Either a filesystem path or an Android content URI. */
        std::string path;

        int width = 0;
        int height = 0;
        int frame_rate = 0;
    };

    encoder();
    ~encoder();

    encoder(const encoder &) = delete;
    encoder &operator=(const encoder &) = delete;
    encoder(encoder &&) = delete;
    encoder &operator=(encoder &&) = delete;

    bool open(const config &settings);

    /** Writes the next frame as tightly packed top-left RGBA8 rows. */
    bool write_video(const std::uint8_t *rgba);

    /** Writes interleaved 48 kHz stereo 16-bit audio before the next video
        frame; call it in presentation order. */
    bool write_audio(const std::int16_t *pcm, std::size_t frames);

    bool finish();

    /** Stops encoding and removes the partial output. */
    void cancel();

    [[nodiscard]] encoder_error error() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::video

#endif // MANOTETE_ENGINE_VIDEO_ENCODER_H
