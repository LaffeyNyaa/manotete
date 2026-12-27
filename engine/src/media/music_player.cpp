#include "manotete/engine/media/music_player.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/state_guard.h"

namespace manotete::engine::media {
namespace {
/// One resampled stereo frame from the ring.
struct ring_stereo_frame {
    float left = 0.0F;
    float right = 0.0F;
};

/// The start, the end and the seconds of one fade; bundled because three
/// adjacent floats invite passing them in the wrong order.
struct fade_request {
    float from_gain = 0.0F;
    float to_gain = 0.0F;
    float seconds = 0.0F;
};

/// What one `play` call settled on: keep the track that plays or waits, resume
/// the interrupted one, or switch to a freshly decoded ring.
enum class music_action : std::uint8_t { Keep, Resume, Switch };
} // namespace

std::uint64_t
audio_codec::write_music_frames(const std::shared_ptr<music_ring> &stream,
                                std::span<const float> interleaved,
                                std::uint64_t write) {
    const std::size_t capacity = stream->capacity();
    const std::size_t total = interleaved.size() / 2U;

    std::size_t done = 0;

    while (done < total && !stream->cancel.load(std::memory_order_acquire)) {
        const std::uint64_t used =
            write - stream->read.load(std::memory_order_acquire);

        const std::size_t available =
            used >= capacity ? 0U : capacity - static_cast<std::size_t>(used);

        if (available == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }

        const std::size_t chunk = std::min(total - done, available);

        for (std::size_t frame = 0; frame < chunk; ++frame) {
            const auto slot =
                static_cast<std::size_t>((write + frame) % capacity);

            const std::span<const float> input =
                interleaved.subspan((done + frame) * 2U, 2U);

            stream->data.at(slot * 2U) = input.front();

            stream->data.at((slot * 2U) + 1U) = input.subspan(1U).front();
        }

        done += chunk;
        write += chunk;
        stream->write.store(write, std::memory_order_release);
    }

    return write;
}

void audio_codec::end_music_stream(const std::shared_ptr<music_ring> &stream) {
    stream->ended.store(true, std::memory_order_release);
}

void audio_codec::fail_music_stream(const std::shared_ptr<music_ring> &stream) {
    stream->failed.store(true, std::memory_order_release);
    stream->ended.store(true, std::memory_order_release);
}

void audio_codec::append_interleaved_stereo(std::vector<float> &out,
                                            std::span<const float> left,
                                            std::span<const float> right) {
    const std::size_t frames = std::min(left.size(), right.size());
    const std::size_t start = out.size();
    out.resize(start + (frames * 2U));

    for (std::size_t frame = 0; frame < frames; ++frame) {
        // Both spans were clipped to `frames`, so each index is in range.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
        out.at(start + (frame * 2U)) = left[frame];
        // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
        out.at(start + (frame * 2U) + 1U) = right[frame];
    }
}

void audio_codec::resample_stereo_to(std::vector<float> &samples, int &rate,
                                     int target_rate) {
    if (target_rate > 0 && rate != target_rate) {
        samples = resample_interleaved(samples, 2U, rate, target_rate);
        rate = target_rate;
    }
}

struct music_player::impl {
    explicit impl(SDL_Mutex *mutex) : lock(mutex) {}

    SDL_Mutex *lock;
    music_playback music;
    music_request music_next;
    music_fade music_envelope;
    float volume = 0.05F;
    bool music_stopping = false;
    std::atomic<bool> music_end_flag{false};
    std::atomic<bool> music_fail_flag{false};

    /// The music decode threads; the device teardown joins them before it
    /// frees the stream and the lock, so no decoder outlives what it reads.
    core::background_task_set music_decoders;

    /// Linearly resamples one frame out of the ring at `fraction` between it
    /// and the next frame.
    static ring_stereo_frame sample_ring(const music_ring &stream,
                                         std::uint64_t frame, double fraction,
                                         std::uint64_t available);

    /// The envelope that moves across exactly `request.seconds`; a zero length
    /// moves it in one step, so asking for a cut never divides by zero.
    static music_fade envelope_to(const fade_request &request);

    /// True when `track_path` is the recording `path` in the requested looping
    /// mode.
    static bool same_track(const std::string &track_path,
                           const music_ring &ring, const std::string &path,
                           bool loop);

    void set_fade(float from_gain, float to_gain, float seconds);
    void fade_current_to(float to_gain, float seconds);
    float next_fade_gain();
    void clear_flags();

    void start_music_decoder(const std::shared_ptr<music_ring> &stream,
                             const std::string &path);

    [[nodiscard]] bool music_interrupted() const;
    void cancel_request();
    void release_music();
    void start_music(music_request request);

    music_request launch_music(const std::string &path, float gain, bool loop,
                               float fade_seconds);

    [[nodiscard]] bool music_silent() const;
    std::size_t mix_music_block(std::span<float> block);
    bool advance_music_transition();

    void play(const std::string &path, float gain, bool loop,
              float fade_seconds);

    void stop(float fade_seconds);
    void set_loop(bool loop);
    void set_volume(float value);
    void mix(float *buffer, std::size_t frames);
    [[nodiscard]] bool active() const;
    bool take_ended();
    bool take_failed();
};

ring_stereo_frame music_player::impl::sample_ring(const music_ring &stream,
                                                  std::uint64_t frame,
                                                  double fraction,
                                                  std::uint64_t available) {
    const std::size_t capacity = stream.capacity();

    const auto value = [&stream, capacity](std::uint64_t index,
                                           std::size_t channel) {
        const auto slot = static_cast<std::size_t>(index % capacity);
        return stream.data.at((slot * 2U) + channel);
    };

    const auto linear = [&value, frame, available,
                         fraction](std::size_t channel) {
        const float first = value(frame, channel);

        const float second =
            frame + 1U < available ? value(frame + 1U, channel) : first;

        const auto weight = static_cast<float>(fraction);

        return (first * (1.0F - weight)) + (second * weight);
    };

    return ring_stereo_frame{.left = linear(0U), .right = linear(1U)};
}

music_fade music_player::impl::envelope_to(const fade_request &request) {
    const float distance = std::fabs(request.to_gain - request.from_gain);

    const float step =
        request.seconds > 0.0F
            ? distance / (request.seconds * static_cast<float>(audio_rate))
            : distance;

    return music_fade{
        .gain = request.from_gain,
        .target = request.to_gain,
        .step = step,
    };
}

bool music_player::impl::same_track(const std::string &track_path,
                                    const music_ring &ring,
                                    const std::string &path, bool loop) {
    return track_path == path &&
           ring.loop.load(std::memory_order_acquire) == loop;
}

void music_player::impl::set_fade(float from_gain, float to_gain,
                                  float seconds) {
    music_envelope = envelope_to(fade_request{
        .from_gain = from_gain,
        .to_gain = to_gain,
        .seconds = seconds,
    });
}

void music_player::impl::fade_current_to(float to_gain, float seconds) {
    set_fade(music_envelope.gain, to_gain, seconds);
}

/// Advances the envelope by one output frame and returns the gain that frame
/// plays at, so the ramp never steps at block boundaries.
float music_player::impl::next_fade_gain() {
    const float gain = music_envelope.gain;

    if (gain < music_envelope.target) {
        music_envelope.gain =
            std::min(gain + music_envelope.step, music_envelope.target);
    } else {
        music_envelope.gain =
            std::max(gain - music_envelope.step, music_envelope.target);
    }

    return gain;
}

void music_player::impl::clear_flags() {
    music_end_flag.store(false, std::memory_order_relaxed);
    music_fail_flag.store(false, std::memory_order_relaxed);
}

/// Starts the decoder for `stream`; when no thread can start, the stream
/// latches the failure and the end, so the mixer reports a decode failure
/// instead of waiting for samples that never arrive. The path travels behind a
/// shared pointer because the queued job is moved while being stored, and a
/// captured `std::string` makes that move allocate.
/// @throws std::bad_alloc when a container or string grows.
void music_player::impl::start_music_decoder(
    const std::shared_ptr<music_ring> &stream, const std::string &path) {
    const auto source = std::make_shared<const std::string>(path);
    const bool mp3 = audio_format_probe::detect(path) == audio_format::Mp3;

    if (music_decoders.start([ring = stream, source, mp3] {
            if (mp3) {
                audio_codec::stream_mp3_music(ring, *source);
            } else {
                audio_codec::stream_ogg_music(ring, *source);
            }
        })) {
        return;
    }

    stream->failed.store(true, std::memory_order_release);
    stream->ended.store(true, std::memory_order_release);
}

/// True while a switch or a stop waits for the outgoing track to fade out.
bool music_player::impl::music_interrupted() const {
    return music_next.stream != nullptr || music_stopping;
}

/// Cancels and drops the waiting switch; the caller holds the lock.
void music_player::impl::cancel_request() {
    if (music_next.stream != nullptr) {
        music_next.stream->cancel.store(true, std::memory_order_release);
    }

    music_next = music_request{};
}

/// Cancels and drops the track that plays; the caller holds the lock.
void music_player::impl::release_music() {
    if (music.stream != nullptr) {
        music.stream->cancel.store(true, std::memory_order_release);
    }

    music = music_playback{};
}

/// Installs `request` as the track that plays, fading it in from silence; the
/// caller holds the lock.
void music_player::impl::start_music(music_request request) {
    music = music_playback{};
    music.stream = std::move(request.stream);
    music.path = std::move(request.path);
    music.source_gain = request.source_gain;

    set_fade(0.0F, 1.0F, request.fade_seconds);
}

/// Starts the decoder for a fresh ring and bundles the request that plays it.
/// @throws std::bad_alloc when a container or string grows.
music_request music_player::impl::launch_music(const std::string &path,
                                               float gain, bool loop,
                                               float fade_seconds) {
    auto stream = std::make_shared<music_ring>(music_ring_frames);

    stream->loop.store(loop, std::memory_order_release);
    start_music_decoder(stream, path);

    music_request request;
    request.stream = std::move(stream);
    request.path = path;
    request.source_gain = gain;
    request.fade_seconds = fade_seconds;
    return request;
}

/// True when the current track no longer produces sound, so a deferred switch
/// or stop may run at once instead of waiting for the envelope. An envelope
/// still heading up never counts, or the silence at the start of a fade-in
/// would read as a finished fade.
bool music_player::impl::music_silent() const {
    if (music.stream == nullptr || music.finished ||
        music.stream->failed.load(std::memory_order_acquire)) {
        return true;
    }

    return music_envelope.target <= 0.0F && music_envelope.gain <= 0.0F;
}

/// Mixes at most one block of the current track into `block`; returns how
/// many frames it produced, which is zero while the track has no decoded
/// samples yet.
std::size_t music_player::impl::mix_music_block(std::span<float> block) {
    const std::shared_ptr<music_ring> &ring = music.stream;

    if (ring == nullptr || music.finished) {
        return 0;
    }

    if (ring->failed.load(std::memory_order_acquire)) {
        music.finished = true;

        if (music_envelope.target > 0.0F) {
            music_fail_flag.store(true, std::memory_order_relaxed);
        }

        return 0;
    }

    const int source_rate = ring->sample_rate.load(std::memory_order_acquire);

    if (source_rate <= 0) {
        return 0;
    }

    const float base_gain = music_playback_gain(music.source_gain, volume);

    const double ratio =
        static_cast<double>(source_rate) / static_cast<double>(audio_rate);

    const std::uint64_t first = ring->read.load(std::memory_order_acquire);

    std::uint64_t last = first;
    std::size_t frame = 0;

    const std::size_t count =
        block.size() / static_cast<std::size_t>(audio_channels);

    while (frame < count) {
        const auto source_frame = static_cast<std::uint64_t>(music.position);

        const std::uint64_t available =
            ring->write.load(std::memory_order_acquire);

        const double fraction =
            music.position - static_cast<double>(source_frame);

        if (source_frame < first || source_frame >= available ||
            (fraction > 0.0 && source_frame + 1U >= available &&
             !ring->ended.load(std::memory_order_acquire))) {
            break;
        }

        const ring_stereo_frame value =
            sample_ring(*ring, source_frame, fraction, available);

        const std::span stereo =
            block.subspan(frame * static_cast<std::size_t>(audio_channels), 2);

        const float gain = base_gain * next_fade_gain();

        stereo.front() += value.left * gain;
        stereo.subspan(1).front() += value.right * gain;

        music.position += ratio;
        last = source_frame;
        ++frame;
    }

    if (last > first) {
        ring->read.store(last, std::memory_order_release);
    }

    if (frame < count && ring->ended.load(std::memory_order_acquire) &&
        static_cast<std::uint64_t>(music.position) + 1U >=
            ring->write.load(std::memory_order_acquire)) {
        music.finished = true;

        if (music_envelope.target > 0.0F) {
            if (ring->failed.load(std::memory_order_acquire)) {
                music_fail_flag.store(true, std::memory_order_relaxed);
            } else {
                music_end_flag.store(true, std::memory_order_relaxed);
            }
        }
    }

    return frame;
}

/// Runs the switch or stop that waited for the outgoing fade; returns true when
/// it changed what plays, which lets the mix fill the rest of the block with
/// the new track instead of leaving a silent hole in it.
/// @throws std::bad_alloc when a container or string grows.
bool music_player::impl::advance_music_transition() {
    if (!music_interrupted() || !music_silent()) {
        return false;
    }

    music_request request = std::move(music_next);

    music_next = music_request{};
    release_music();
    music_stopping = false;

    if (request.stream != nullptr) {
        start_music(std::move(request));
        return true;
    }

    music_envelope = music_fade{};

    return true;
}

void music_player::impl::play(const std::string &path, float gain, bool loop,
                              float fade_seconds) {
    music_action action = music_action::Switch;

    {
        const state_guard guard{lock};

        const bool matches_current =
            music.stream != nullptr &&
            same_track(music.path, *music.stream, path, loop);

        const bool matches_next =
            music_next.stream != nullptr &&
            same_track(music_next.path, *music_next.stream, path, loop);

        const bool interrupted = music_interrupted();
        const bool drained = music.finished;

        if (matches_next || (matches_current && !interrupted && !drained)) {
            action = music_action::Keep;
        } else if (matches_current && !music_silent()) {
            action = music_action::Resume;
        }

        if (action == music_action::Resume) {
            cancel_request();
            music_stopping = false;

            fade_current_to(1.0F, fade_seconds);
            clear_flags();
        }
    }

    if (action != music_action::Switch) {
        return;
    }

    music_request request = launch_music(path, gain, loop, fade_seconds);

    {
        const state_guard guard{lock};

        cancel_request();
        clear_flags();
        music_stopping = false;

        if (music_silent() || fade_seconds <= 0.0F) {
            release_music();
            start_music(std::move(request));
        } else {
            music_next = std::move(request);
            fade_current_to(0.0F, fade_seconds);
        }
    }
}

void music_player::impl::stop(float fade_seconds) {
    const state_guard guard{lock};

    cancel_request();
    clear_flags();

    if (music_silent() || fade_seconds <= 0.0F) {
        release_music();
        music_stopping = false;
        music_envelope = music_fade{};
    } else {
        music_stopping = true;
        fade_current_to(0.0F, fade_seconds);
    }
}

void music_player::impl::set_loop(bool loop) {
    std::string path;
    float gain = 1.0F;
    bool restart = false;

    {
        const state_guard guard{lock};

        if (music.stream != nullptr) {
            music.stream->loop.store(loop, std::memory_order_release);
        }

        if (music_next.stream != nullptr) {
            music_next.stream->loop.store(loop, std::memory_order_release);
        }

        restart = loop && music.stream != nullptr && !music.path.empty() &&
                  music_next.stream == nullptr &&
                  !music.stream->failed.load(std::memory_order_acquire) &&
                  (music.finished ||
                   music.stream->ended.load(std::memory_order_acquire));

        if (restart) {
            path = music.path;
            gain = music.source_gain;
        }
    }

    if (!restart) {
        return;
    }

    music_request request = launch_music(path, gain, true, music_fade_seconds);

    {
        const state_guard guard{lock};

        clear_flags();
        music_stopping = false;

        music_next = std::move(request);
        fade_current_to(0.0F, music_fade_seconds);
    }
}

void music_player::impl::set_volume(float value) {
    const state_guard guard{lock};
    volume = SDL_clamp(value, 0.0F, 1.0F);
}

void music_player::impl::mix(float *buffer, std::size_t frames) {
    std::size_t offset = 0;

    const auto channels = static_cast<std::size_t>(audio_channels);

    while (offset < frames) {
        offset +=
            mix_music_block(std::span<float>{buffer, frames * channels}.subspan(
                offset * channels));

        if (!advance_music_transition()) {
            break;
        }
    }
}

bool music_player::impl::active() const {
    const state_guard guard{lock};

    return !music_stopping && (music_next.stream != nullptr ||
                               (music.stream != nullptr && !music.finished));
}

bool music_player::impl::take_ended() {
    return music_end_flag.exchange(false, std::memory_order_acq_rel);
}

bool music_player::impl::take_failed() {
    return music_fail_flag.exchange(false, std::memory_order_acq_rel);
}

music_player::music_player(SDL_Mutex *lock)
    : impl_(std::make_unique<impl>(lock)) {}

music_player::~music_player() = default;

void music_player::play(const std::string &path, float gain, bool loop,
                        float fade_seconds) {
    impl_->play(path, gain, loop, fade_seconds);
}

void music_player::stop(float fade_seconds) { impl_->stop(fade_seconds); }

void music_player::set_loop(bool loop) { impl_->set_loop(loop); }

void music_player::set_volume(float volume) { impl_->set_volume(volume); }

void music_player::mix(float *buffer, std::size_t frames) {
    impl_->mix(buffer, frames);
}

bool music_player::active() const { return impl_->active(); }

bool music_player::take_ended() { return impl_->take_ended(); }

bool music_player::take_failed() { return impl_->take_failed(); }

void music_player::join_decoders() { impl_->music_decoders.join_all(); }
} // namespace manotete::engine::media
