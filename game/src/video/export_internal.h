#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "mano/engine/video/encoder.h"

namespace mano::game::video {

/** What one export run hands to its encoder worker: the destination and the
    interleaved 48 kHz stereo PCM the timeline mixer produced. */
struct encode_settings {
    std::string path;
    std::string pcm_path;
    int width = 0;
    int height = 0;
    int frame_rate = 0;
};

/** Encodes captured frames on its own thread so the main thread only renders
    and pushes them; the bounded queue applies back-pressure instead of dropping
    frames, which would desync the fixed-frame-rate preview. */
class encoder_worker {
  public:
    encoder_worker();
    ~encoder_worker();

    encoder_worker(const encoder_worker &) = delete;
    encoder_worker &operator=(const encoder_worker &) = delete;

    /** Opens the encoder and starts the thread; false when the thread could
        not start. */
    bool start(const encode_settings &settings);

    /** True while the queue has room for another frame. */
    bool can_push() const;

    /** Queues one tightly packed top-left RGBA8 frame; false when the worker
        stopped or the queue is full. */
    bool push(std::vector<std::uint8_t> rgba);

    /** Stops capturing; the worker drains the queue, writes the remaining
        audio and finishes the file. */
    void finish();

    /** Stops the worker and removes the partial output; joins the thread. */
    void cancel();

    /** True once the worker left its loop, successfully or not. */
    bool finished() const;

    bool failed() const;
    bool unsupported() const;

    /** Valid once `finished` is true. */
    engine::video::encoder_error error() const;

    /** Frames whose audio and video have been written. */
    std::size_t encoded() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::game::video
