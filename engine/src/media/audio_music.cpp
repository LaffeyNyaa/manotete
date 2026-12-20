#include "manotete/engine/media/audio_music.h"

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
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_state.h"

namespace manotete::engine::media::audio_detail {
std::uint64_t write_music_frames(const std::shared_ptr<music_ring> &stream,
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

void end_music_stream(const std::shared_ptr<music_ring> &stream) {
    stream->ended.store(true, std::memory_order_release);
}

void fail_music_stream(const std::shared_ptr<music_ring> &stream) {
    stream->failed.store(true, std::memory_order_release);
    stream->ended.store(true, std::memory_order_release);
}

void append_interleaved_stereo(std::vector<float> &out,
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

void resample_stereo_to(std::vector<float> &samples, int &rate,
                        int target_rate) {
    if (target_rate > 0 && rate != target_rate) {
        samples = resample_interleaved(samples, 2U, rate, target_rate);
        rate = target_rate;
    }
}

namespace {
/// One resampled stereo frame from the ring.
struct stereo_frame {
    float left = 0.0F;
    float right = 0.0F;
};

stereo_frame sample_ring(const music_ring &stream, std::uint64_t frame,
                         double fraction, std::uint64_t available) {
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

    return stereo_frame{.left = linear(0U), .right = linear(1U)};
}

/// The start, the end and the seconds of one fade; bundled because three
/// adjacent floats invite passing them in the wrong order.
struct fade_request {
    float from_gain = 0.0F;
    float to_gain = 0.0F;
    float seconds = 0.0F;
};

/// The envelope that moves across exactly `request.seconds`; a zero length
/// moves it in one step, so asking for a cut never divides by zero.
music_fade envelope_to(const fade_request &request) {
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

/// Points the envelope from `from_gain` to `to_gain` over `seconds`.
void set_fade(audio_state &state, float from_gain, float to_gain,
              float seconds) {
    state.music_envelope = envelope_to(fade_request{
        .from_gain = from_gain,
        .to_gain = to_gain,
        .seconds = seconds,
    });
}

/// Points the envelope from wherever it currently stands to `to_gain` over
/// `seconds`.
void fade_current_to(audio_state &state, float to_gain, float seconds) {
    set_fade(state, state.music_envelope.gain, to_gain, seconds);
}

/// Advances the envelope by one output frame and returns the gain that frame
/// plays at, so the ramp never steps at block boundaries.
float next_fade_gain(music_fade &envelope) {
    const float gain = envelope.gain;

    if (gain < envelope.target) {
        envelope.gain = std::min(gain + envelope.step, envelope.target);
    } else {
        envelope.gain = std::max(gain - envelope.step, envelope.target);
    }

    return gain;
}

/// Starts the decoder for `stream`; when no thread can start, the stream
/// latches the failure and the end, so the mixer reports a decode failure
/// instead of waiting for samples that never arrive. The path travels behind a
/// shared pointer because the queued job is moved while being stored, and a
/// captured `std::string` makes that move allocate.
void start_music_decoder(audio_state &state,
                         const std::shared_ptr<music_ring> &stream,
                         const std::string &path) {
    const auto source = std::make_shared<const std::string>(path);
    const bool mp3 = detect_audio_format(path) == audio_format::Mp3;

    if (state.music_decoders.start([ring = stream, source, mp3] {
            if (mp3) {
                stream_mp3_music(ring, *source);
            } else {
                stream_ogg_music(ring, *source);
            }
        })) {
        return;
    }

    stream->failed.store(true, std::memory_order_release);
    stream->ended.store(true, std::memory_order_release);
}

/// True when `track_path` is the recording `path` in the requested looping
/// mode.
bool same_track(const std::string &track_path, const music_ring &ring,
                const std::string &path, bool loop) {
    return track_path == path &&
           ring.loop.load(std::memory_order_acquire) == loop;
}

/// True while a switch or a stop waits for the outgoing track to fade out.
bool music_interrupted(const audio_state &state) {
    return state.music_next.stream != nullptr || state.music_stopping;
}

void clear_flags(audio_state &state) {
    state.music_end_flag.store(false, std::memory_order_relaxed);
    state.music_fail_flag.store(false, std::memory_order_relaxed);
}

/// Cancels and drops the waiting switch; the caller holds the lock.
void cancel_request(audio_state &state) {
    if (state.music_next.stream != nullptr) {
        state.music_next.stream->cancel.store(true, std::memory_order_release);
    }

    state.music_next = music_request{};
}

/// Cancels and drops the track that plays; the caller holds the lock.
void release_music(audio_state &state) {
    if (state.music.stream != nullptr) {
        state.music.stream->cancel.store(true, std::memory_order_release);
    }

    state.music = music_playback{};
}

/// Installs `request` as the track that plays, fading it in from silence; the
/// caller holds the lock.
void start_music(audio_state &state, music_request request) {
    state.music = music_playback{};
    state.music.stream = std::move(request.stream);
    state.music.path = std::move(request.path);
    state.music.source_gain = request.source_gain;

    set_fade(state, 0.0F, 1.0F, request.fade_seconds);
}

/// Starts the decoder for a fresh ring and bundles the request that plays it.
music_request launch_music(audio_state &state, const std::string &path,
                           float gain, bool loop, float fade_seconds) {
    auto stream = std::make_shared<music_ring>(music_ring_frames);

    stream->loop.store(loop, std::memory_order_release);
    start_music_decoder(state, stream, path);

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
bool music_silent(const audio_state &state) {
    const music_playback &music = state.music;

    if (music.stream == nullptr || music.finished ||
        music.stream->failed.load(std::memory_order_acquire)) {
        return true;
    }

    return state.music_envelope.target <= 0.0F &&
           state.music_envelope.gain <= 0.0F;
}

enum class music_action : std::uint8_t { Keep, Resume, Switch };

/// Mixes at most one block of the current track into `block`; returns how
/// many frames it produced, which is zero while the track has no decoded
/// samples yet.
std::size_t mix_music_block(audio_state &state, std::span<float> block) {
    music_playback &music = state.music;
    const std::shared_ptr<music_ring> &ring = music.stream;

    if (ring == nullptr || music.finished) {
        return 0;
    }

    if (ring->failed.load(std::memory_order_acquire)) {
        music.finished = true;

        if (state.music_envelope.target > 0.0F) {
            state.music_fail_flag.store(true, std::memory_order_relaxed);
        }

        return 0;
    }

    const int source_rate = ring->sample_rate.load(std::memory_order_acquire);

    if (source_rate <= 0) {
        return 0;
    }

    const float base_gain =
        music_playback_gain(music.source_gain, state.music_volume);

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

        const stereo_frame value =
            sample_ring(*ring, source_frame, fraction, available);

        const std::span stereo =
            block.subspan(frame * static_cast<std::size_t>(audio_channels), 2);

        const float gain = base_gain * next_fade_gain(state.music_envelope);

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

        if (state.music_envelope.target > 0.0F) {
            if (ring->failed.load(std::memory_order_acquire)) {
                state.music_fail_flag.store(true, std::memory_order_relaxed);
            } else {
                state.music_end_flag.store(true, std::memory_order_relaxed);
            }
        }
    }

    return frame;
}

/// Runs the switch or stop that waited for the outgoing fade; returns true when
/// it changed what plays, which lets the mix fill the rest of the block with
/// the new track instead of leaving a silent hole in it.
bool advance_music_transition(audio_state &state) {
    if (!music_interrupted(state)) {
        return false;
    }

    if (!music_silent(state)) {
        return false;
    }

    music_request request = std::move(state.music_next);

    state.music_next = music_request{};
    release_music(state);
    state.music_stopping = false;

    if (request.stream != nullptr) {
        start_music(state, std::move(request));
        return true;
    }

    state.music_envelope = music_fade{};

    return true;
}
} // namespace

void set_music_volume(audio_state &state, float volume) {
    const state_guard guard = lock_state(state);
    state.music_volume = SDL_clamp(volume, 0.0F, 1.0F);
}

void play_music(audio_state &state, const std::string &path, float gain,
                bool loop, float fade_seconds) {
    if (state.stream == nullptr) {
        // Without a device the mixer never drains the ring, so a decode thread
        // would fill it and then poll forever; stay silent instead.
        return;
    }

    music_action action = music_action::Switch;

    {
        const state_guard guard = lock_state(state);

        const bool matches_current =
            state.music.stream != nullptr &&
            same_track(state.music.path, *state.music.stream, path, loop);

        const bool matches_next =
            state.music_next.stream != nullptr &&
            same_track(state.music_next.path, *state.music_next.stream, path,
                       loop);

        const bool interrupted = music_interrupted(state);
        const bool drained = state.music.finished;

        if (matches_next || (matches_current && !interrupted && !drained)) {
            action = music_action::Keep;
        } else if (matches_current && !music_silent(state)) {
            action = music_action::Resume;
        }

        if (action == music_action::Resume) {
            cancel_request(state);
            state.music_stopping = false;

            fade_current_to(state, 1.0F, fade_seconds);
            clear_flags(state);
        }
    }

    if (action != music_action::Switch) {
        return;
    }

    music_request request = launch_music(state, path, gain, loop, fade_seconds);

    {
        const state_guard guard = lock_state(state);

        cancel_request(state);
        clear_flags(state);
        state.music_stopping = false;

        if (music_silent(state) || fade_seconds <= 0.0F) {
            release_music(state);
            start_music(state, std::move(request));
        } else {
            state.music_next = std::move(request);
            fade_current_to(state, 0.0F, fade_seconds);
        }
    }
}

void stop_music(audio_state &state, float fade_seconds) {
    const state_guard guard = lock_state(state);

    cancel_request(state);
    clear_flags(state);

    if (music_silent(state) || fade_seconds <= 0.0F) {
        release_music(state);
        state.music_stopping = false;
        state.music_envelope = music_fade{};
    } else {
        state.music_stopping = true;
        fade_current_to(state, 0.0F, fade_seconds);
    }
}

void set_music_loop(audio_state &state, bool loop) {
    std::string path;
    float gain = 1.0F;
    bool restart = false;

    {
        const state_guard guard = lock_state(state);

        const music_playback &music = state.music;

        if (music.stream != nullptr) {
            music.stream->loop.store(loop, std::memory_order_release);
        }

        if (state.music_next.stream != nullptr) {
            state.music_next.stream->loop.store(loop,
                                                std::memory_order_release);
        }

        restart = loop && music.stream != nullptr && !music.path.empty() &&
                  state.music_next.stream == nullptr &&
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

    music_request request =
        launch_music(state, path, gain, true, music_fade_seconds);

    {
        const state_guard guard = lock_state(state);

        clear_flags(state);
        state.music_stopping = false;

        state.music_next = std::move(request);
        fade_current_to(state, 0.0F, music_fade_seconds);
    }
}

void mix_music(audio_state &state, float *buffer, std::size_t frames) {
    std::size_t offset = 0;
    const auto channels = static_cast<std::size_t>(audio_channels);

    while (offset < frames) {
        offset += mix_music_block(
            state, std::span<float>{buffer, frames * channels}.subspan(
                       offset * channels));

        if (!advance_music_transition(state)) {
            break;
        }
    }
}

bool music_active(audio_state &state) {
    const state_guard guard = lock_state(state);

    const bool active =
        !state.music_stopping &&
        (state.music_next.stream != nullptr ||
         (state.music.stream != nullptr && !state.music.finished));

    return active;
}

bool take_music_ended(audio_state &state) {
    return state.music_end_flag.exchange(false, std::memory_order_acq_rel);
}

bool take_music_failed(audio_state &state) {
    return state.music_fail_flag.exchange(false, std::memory_order_acq_rel);
}
} // namespace manotete::engine::media::audio_detail
