#ifndef MANOTETE_GAME_VIDEO_ENCODER_WORKER_H
#define MANOTETE_GAME_VIDEO_ENCODER_WORKER_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/video/encoder.h"

namespace manotete::game::video {
/// Destination and the interleaved 48 kHz stereo PCM the mixer produced.
struct encode_settings {
    std::string path;
    std::string pcm_path;
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};

/// Encodes on its own thread; the bounded queue applies back-pressure instead
/// of dropping frames, which would desync the fixed-frame-rate preview.
class encoder_worker {
  public:
    encoder_worker();
    ~encoder_worker();

    encoder_worker(const encoder_worker &) = delete;
    encoder_worker &operator=(const encoder_worker &) = delete;
    encoder_worker(encoder_worker &&) = delete;
    encoder_worker &operator=(encoder_worker &&) = delete;

    /// @throws std::bad_alloc or std::runtime_error when opening the encoder or
    /// starting the worker fails. Opens the encoder and starts the worker
    /// thread.
    bool start(const encode_settings &settings);

    /// True while the queue has room for another frame.
    [[nodiscard]] bool can_push() const;

    /// Queues one tightly packed top-left RGBA8 frame.
    bool push(std::vector<std::uint8_t> rgba);

    /// Stops capturing; the worker drains the queue, writes the remaining
    /// audio and finishes the file.
    /// @throws std::bad_alloc or std::runtime_error on allocation or encoder
    /// teardown.
    void finish();

    /// Stops the worker and removes the partial output; joins the thread.
    void cancel();

    /// True once the worker left its loop, successfully or not.
    [[nodiscard]] bool finished() const;

    [[nodiscard]] bool failed() const;
    [[nodiscard]] bool unsupported() const;

    /// Valid once `finished` is true.
    [[nodiscard]] engine::video::encoder_error error() const;

    [[nodiscard]] std::size_t encoded() const;

  private:
    static engine::video::encoder_error
    write_cause(engine::video::encoder &encoder);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_ENCODER_WORKER_H
