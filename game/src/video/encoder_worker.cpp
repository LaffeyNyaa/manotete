#include "manotete/game/video/encoder_worker.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <ios>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"
#include "manotete/game/video/pcm_block_reader.h"

namespace manotete::game::video {
namespace {
constexpr int export_sample_rate = 48000;
constexpr std::size_t queue_limit = 4;

/// A failed write that recorded no cause still failed on video.
/// @param encoder Encoder worker receiving the encoded frames.
engine::video::encoder_error write_cause(engine::video::encoder &encoder) {
    const engine::video::encoder_error cause = encoder.error();

    return cause == engine::video::encoder_error::None
               ? engine::video::encoder_error::VideoFailed
               : cause;
}
} // namespace

struct encoder_worker::impl {
    encode_settings settings;
    std::thread thread;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::vector<std::uint8_t>> queue;
    bool finish_requested = false;
    bool cancel_requested = false;
    std::atomic<bool> finished{false};
    std::atomic<bool> failed{false};
    std::atomic<bool> unsupported{false};
    std::atomic<std::size_t> encoded{0};

    std::atomic<int> error{
        static_cast<int>(engine::video::encoder_error::None)};

    void run();
    bool stop_requested();

    void stop(engine::video::encoder &encoder, bool opened,
              engine::video::encoder_error cause);

    /// Waits for the next queued frame; true when the queue ran dry instead,
    /// meaning the finish request arrived and the audio tail should drain.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool await_frame(std::vector<std::uint8_t> &frame);

    /// Pumps queued frames until a finish request drains the queue; every exit
    /// stops the encoder or cancels the job.
    /// @param encoder Encoder worker receiving the encoded frames.
    /// @param pcm Caller-owned PCM buffer filled by the call.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param frames Count or index used by frames.
    void encode_frames(engine::video::encoder &encoder, std::ifstream &pcm,
                       std::vector<std::int16_t> &audio, std::size_t frames);

    bool write_frame(engine::video::encoder &encoder, std::ifstream &pcm,
                     std::vector<std::int16_t> &audio, std::size_t frames,
                     const std::vector<std::uint8_t> &frame);

    /// Writes the remaining audio after the last frame, then closes the
    /// stream; false when any write stopped the encoder.
    /// @param encoder Encoder worker receiving the encoded frames.
    /// @param pcm Caller-owned PCM buffer filled by the call.
    /// @param audio Borrowed audio state or captured voice data for this frame.
    /// @param frames Count or index used by frames.
    /// @return True when the operation succeeded; false on refusal or failure.
    bool drain_tail(engine::video::encoder &encoder, std::ifstream &pcm,
                    std::vector<std::int16_t> &audio, std::size_t frames);
};

bool encoder_worker::impl::stop_requested() {
    std::scoped_lock lock(mutex);
    return cancel_requested;
}

void encoder_worker::impl::stop(engine::video::encoder &encoder, bool opened,
                                engine::video::encoder_error cause) {
    if (opened) {
        encoder.cancel();
    }

    error.store(static_cast<int>(cause));
    unsupported.store(cause == engine::video::encoder_error::Unsupported);
    failed.store(cause != engine::video::encoder_error::None);
    finished.store(true);
}

bool encoder_worker::impl::await_frame(std::vector<std::uint8_t> &frame) {
    bool draining = false;

    {
        std::unique_lock lock(mutex);

        wake.wait(lock, [this] {
            return cancel_requested || finish_requested || !queue.empty();
        });

        if (!cancel_requested) {
            if (!queue.empty()) {
                frame = std::move(queue.front());
                queue.pop_front();
            } else {
                draining = true;
            }
        }
    }

    return draining;
}

bool encoder_worker::impl::write_frame(engine::video::encoder &encoder,
                                       std::ifstream &pcm,
                                       std::vector<std::int16_t> &audio,
                                       std::size_t frames,
                                       const std::vector<std::uint8_t> &frame) {
    pcm_block_reader reader(pcm);
    std::ignore = reader.read(audio, frames);

    if (!encoder.write_audio(audio.data(), frames) ||
        !encoder.write_video(frame.data())) {
        stop(encoder, true, write_cause(encoder));
        return false;
    }

    encoded.fetch_add(1);
    return true;
}

bool encoder_worker::impl::drain_tail(engine::video::encoder &encoder,
                                      std::ifstream &pcm,
                                      std::vector<std::int16_t> &audio,
                                      std::size_t frames) {
    pcm_block_reader reader(pcm);
    const std::size_t wanted = frames * 2U;

    while (pcm) {
        const std::size_t read = reader.read(audio, frames);

        if (read == 0) {
            break;
        }

        if (!encoder.write_audio(audio.data(), frames)) {
            stop(encoder, true, encoder.error());
            return false;
        }

        if (read < wanted) {
            break;
        }
    }

    if (!encoder.finish()) {
        stop(encoder, true, encoder.error());
        return false;
    }

    stop(encoder, false, engine::video::encoder_error::None);
    return true;
}

void encoder_worker::impl::encode_frames(engine::video::encoder &encoder,
                                         std::ifstream &pcm,
                                         std::vector<std::int16_t> &audio,
                                         std::size_t frames) {
    for (;;) {
        std::vector<std::uint8_t> frame;
        const bool draining = await_frame(frame);

        if (stop_requested()) {
            stop(encoder, true, engine::video::encoder_error::None);
            return;
        }

        if (!frame.empty()) {
            if (!write_frame(encoder, pcm, audio, frames, frame)) {
                return;
            }

            continue;
        }

        if (!draining) {
            continue;
        }

        drain_tail(encoder, pcm, audio, frames);
        return;
    }
}

void encoder_worker::impl::run() {
    engine::video::encoder encoder;
    bool opened = false;

    try {
        if (stop_requested()) {
            stop(encoder, false, engine::video::encoder_error::None);
            return;
        }

        if (!encoder.open(engine::video::encoder::config{
                .path = settings.path,
                .width = settings.width,
                .height = settings.height,
                .frame_rate = settings.frame_rate,
            })) {
            stop(encoder, true, encoder.error());
            return;
        }

        opened = true;

        const int frames_per_second = settings.frame_rate;
        const int samples_per_frame = export_sample_rate / frames_per_second;

        if (samples_per_frame <= 0 || settings.width <= 0 ||
            settings.height <= 0) {
            stop(encoder, true, engine::video::encoder_error::OpenFailed);
            return;
        }

        std::ifstream pcm(
            engine::platform::file::file_io::native_path(settings.pcm_path),
            std::ios::binary);

        if (!pcm) {
            stop(encoder, true, engine::video::encoder_error::AudioFailed);
            return;
        }

        std::vector<std::int16_t> audio(
            static_cast<std::size_t>(samples_per_frame) * 2U);

        encode_frames(encoder, pcm, audio,
                      static_cast<std::size_t>(samples_per_frame));
    } catch (...) {
        // Uncaught, an exception would terminate the game, so it becomes this
        // export's failure and the partial output is removed here.
        stop(encoder, true,
             opened ? engine::video::encoder_error::VideoFailed
                    : engine::video::encoder_error::OpenFailed);
    }
}

encoder_worker::encoder_worker() : impl_(std::make_unique<impl>()) {}

encoder_worker::~encoder_worker() { cancel(); }

bool encoder_worker::start(const encode_settings &settings) {
    impl_->settings = settings;
    impl_->finished.store(false);
    impl_->failed.store(false);
    impl_->unsupported.store(false);
    impl_->encoded.store(0);
    impl_->error.store(static_cast<int>(engine::video::encoder_error::None));

    try {
        impl_->thread = std::thread([this] { impl_->run(); });
    } catch (...) {
        impl_->finished.store(true);
        impl_->failed.store(true);

        impl_->error.store(
            static_cast<int>(engine::video::encoder_error::OpenFailed));

        return false;
    }

    return true;
}

bool encoder_worker::can_push() const {
    if (impl_->finished.load() || impl_->failed.load()) {
        return false;
    }

    std::scoped_lock lock(impl_->mutex);

    return !impl_->cancel_requested && !impl_->finish_requested &&
           impl_->queue.size() < queue_limit;
}

bool encoder_worker::push(std::vector<std::uint8_t> rgba) {
    {
        std::scoped_lock lock(impl_->mutex);

        if (impl_->cancel_requested || impl_->finish_requested ||
            impl_->queue.size() >= queue_limit) {
            return false;
        }

        impl_->queue.push_back(std::move(rgba));
    }

    impl_->wake.notify_one();
    return true;
}

void encoder_worker::finish() {
    {
        std::scoped_lock lock(impl_->mutex);
        impl_->finish_requested = true;
    }

    impl_->wake.notify_all();
}

void encoder_worker::cancel() {
    {
        std::scoped_lock lock(impl_->mutex);

        if (impl_->cancel_requested) {
            return;
        }

        impl_->cancel_requested = true;
        impl_->finish_requested = true;
        impl_->queue.clear();
    }

    impl_->wake.notify_all();

    if (impl_->thread.joinable()) {
        impl_->thread.join();
    }
}

bool encoder_worker::finished() const { return impl_->finished.load(); }

bool encoder_worker::failed() const { return impl_->failed.load(); }

bool encoder_worker::unsupported() const { return impl_->unsupported.load(); }

engine::video::encoder_error encoder_worker::error() const {
    return static_cast<engine::video::encoder_error>(impl_->error.load());
}

std::size_t encoder_worker::encoded() const { return impl_->encoded.load(); }
} // namespace manotete::game::video
