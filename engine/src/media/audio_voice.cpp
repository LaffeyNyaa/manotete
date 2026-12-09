#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/audio_state.h"

namespace manotete::engine::media {

namespace {

/** The int16 and float voice normalizers share this so their loudness rules
    cannot drift apart. */
float limit_voice_sample(float value) {
    constexpr float headroom = 1.0f - voice_clip_knee;

    const float magnitude = std::fabs(value);

    if (magnitude > voice_clip_knee) {
        const float sign = value < 0.0f ? -1.0f : 1.0f;
        const float excess = magnitude - voice_clip_knee;

        value =
            sign * (voice_clip_knee + headroom * std::tanh(excess / headroom));
    }

    return std::clamp(value, -1.0f, 1.0f);
}

} // namespace

bool voice_floor_blocked(const std::array<float, 3> &source_position,
                         const std::array<float, 3> &listener_position) {
    return std::lroundf(source_position[1] / voice_floor_height) !=
           std::lroundf(listener_position[1] / voice_floor_height);
}

voice_gains compute_voice_gains(const std::array<float, 3> &source_position,
                                const std::array<float, 3> &listener_position,
                                float listener_yaw, float volume) {
    if (voice_floor_blocked(source_position, listener_position)) {
        return voice_gains{};
    }

    const float dx = source_position[0] - listener_position[0];
    const float dy = source_position[1] - listener_position[1];
    const float dz = source_position[2] - listener_position[2];

    const float sine = std::sin(listener_yaw);
    const float cosine = std::cos(listener_yaw);
    const float right = dx * cosine - dz * sine;

    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);

    const float attenuation =
        SDL_clamp(1.0f - distance / voice_max_distance, 0.0f, 1.0f);

    const float pan = SDL_clamp(right / (std::fabs(right) + 1.5f), -1.0f, 1.0f);

    return voice_gains{std::sqrt((1.0f - pan) * 0.5f) * attenuation * volume,
                       std::sqrt((1.0f + pan) * 0.5f) * attenuation * volume};
}

float voice_loudness_gain(float rms) {
    if (rms <= 0.0f) {
        return 1.0f;
    }

    return std::clamp(voice_target_rms / rms, voice_min_gain, voice_max_gain);
}

float pcm16_rms(const std::int16_t *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return 0.0f;
    }

    constexpr float scale = 32767.0f;

    double sum_squares = 0.0;

    for (std::size_t index = 0; index < count; ++index) {
        const float value = static_cast<float>(samples[index]) / scale;

        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(
        static_cast<float>(sum_squares / static_cast<double>(count)));
}

void apply_loudness_gain(std::int16_t *samples, std::size_t count, float gain) {
    if (samples == nullptr) {
        return;
    }

    constexpr float scale = 32767.0f;

    for (std::size_t index = 0; index < count; ++index) {
        const float value = limit_voice_sample(
            static_cast<float>(samples[index]) / scale * gain);

        samples[index] = static_cast<std::int16_t>(value * scale);
    }
}

float normalize_voice_clip(std::int16_t *samples, std::size_t count) {
    const float rms = pcm16_rms(samples, count);

    if (rms <= voice_gate_rms) {
        return 1.0f;
    }

    const float gain = voice_loudness_gain(rms);
    apply_loudness_gain(samples, count, gain);
    return gain;
}

void normalize_voice_clip(float *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return;
    }

    double sum_squares = 0.0;

    for (std::size_t index = 0; index < count; ++index) {
        sum_squares += static_cast<double>(samples[index]) * samples[index];
    }

    const float rms =
        std::sqrt(static_cast<float>(sum_squares / static_cast<double>(count)));

    if (rms <= voice_gate_rms) {
        return;
    }

    const float gain = voice_loudness_gain(rms);

    for (std::size_t index = 0; index < count; ++index) {
        samples[index] = limit_voice_sample(samples[index] * gain);
    }
}

namespace audio_detail {

namespace {

reverb_send select_reverb(const audio_state &state,
                          const voice_utterance &utterance) {
    if (utterance.source_scene >= 0 && state.listener_scene >= 0 &&
        utterance.source_scene != state.listener_scene) {
        return utterance.source_indoor_echo ? reverb_send::WallIndoor
                                            : reverb_send::Wall;
    }

    if (utterance.source_scene >= 0 &&
        utterance.source_scene == state.listener_scene &&
        state.listener_indoor_echo) {
        return reverb_send::Indoor;
    }

    return reverb_send::Dry;
}

bool render_voice_frame(audio_state &state, voice_channel &channel,
                        float *destination) {
    while (!channel.utterances.empty()) {
        voice_utterance &utterance = channel.utterances.front();

        const std::size_t available = utterance.samples.size();

        const std::size_t source_frame =
            static_cast<std::size_t>(utterance.position);

        if (utterance.ended && source_frame >= available) {
            channel.utterances.pop_front();
            continue;
        }

        if (!utterance.ended && source_frame + 1U >= available) {
            return false;
        }

        utterance.gain_left += (utterance.target.left - utterance.gain_left) *
                               voice_gain_smoothing;

        utterance.gain_right +=
            (utterance.target.right - utterance.gain_right) *
            voice_gain_smoothing;

        const double ratio = static_cast<double>(utterance.sample_rate) /
                             static_cast<double>(audio_rate);

        float sample = 0.0f;
        bool closing = false;

        if (source_frame + 1U >= available) {
            sample = utterance.samples[source_frame];
            closing = true;
        } else {
            // Linear interpolation muffled speech resampled from below 48 kHz;
            // cubic is bit-identical at a 1:1 rate and fixes that case.
            const float s1 = utterance.samples[source_frame];
            const float s2 = utterance.samples[source_frame + 1U];

            const float s0 =
                source_frame > 0U ? utterance.samples[source_frame - 1U] : s1;

            const float s3 = source_frame + 2U < available
                                 ? utterance.samples[source_frame + 2U]
                                 : s2;

            const float t = static_cast<float>(
                utterance.position - static_cast<double>(source_frame));

            const float t2 = t * t;
            const float t3 = t2 * t;

            sample = 0.5f * ((2.0f * s1) + (-s0 + s2) * t +
                             (2.0f * s0 - 5.0f * s1 + 4.0f * s2 - s3) * t2 +
                             (-s0 + 3.0f * s1 - 3.0f * s2 + s3) * t3);
        }

        utterance.position += ratio;

        const reverb_send mode =
            utterance.dry ? reverb_send::Dry : select_reverb(state, utterance);

        const float mono_gain =
            0.5f * (utterance.gain_left + utterance.gain_right);

        const float mixed =
            state.reverb.send(sample, mode, utterance.filter, mono_gain);

        destination[0] += mixed * utterance.gain_left;
        destination[1] += mixed * utterance.gain_right;

        if (closing) {
            channel.utterances.pop_front();
        }

        return true;
    }

    return false;
}

} // namespace

void set_voice_volume(audio_state &state, float volume) {
    const state_guard guard = lock_state(state);

    state.voice_volume = SDL_clamp(volume, 0.0f, 1.0f);
}

void set_listener(audio_state &state, const float position[3], float yaw,
                  int listener_scene, bool listener_indoor_echo) {
    const state_guard guard = lock_state(state);

    state.listener_position = {position[0], position[1], position[2]};
    state.listener_yaw = yaw;
    state.listener_scene = listener_scene;
    state.listener_indoor_echo = listener_indoor_echo;
}

void append_voice(audio_state &state, std::uint32_t speaker,
                  std::uint32_t utterance, const clip &chunk,
                  const float source_position[3], bool last, int source_scene,
                  bool source_indoor_echo, const void *owner) {
    if (state.stream == nullptr ||
        (!chunk.samples.empty() && chunk.sample_rate <= 0) ||
        (chunk.samples.empty() && !last)) {
        return;
    }

    const state_guard guard = lock_state(state);

    voice_channel *channel = nullptr;

    for (voice_channel &candidate : state.channels) {
        if (candidate.speaker == speaker && candidate.owner == owner) {
            channel = &candidate;
            break;
        }
    }

    if (chunk.samples.empty()) {
        if (channel != nullptr) {
            for (voice_utterance &queued : channel->utterances) {
                if (queued.id == utterance) {
                    queued.ended = true;
                }
            }
        }

        return;
    }

    if (channel == nullptr) {
        state.channels.push_back({speaker, owner, {}});
        channel = &state.channels.back();
    }

    voice_utterance *newest =
        channel->utterances.empty() ? nullptr : &channel->utterances.back();

    if (newest != nullptr && newest->id == utterance && !newest->ended) {
        newest->samples.insert(newest->samples.end(), chunk.samples.begin(),
                               chunk.samples.end());

        newest->ended = last;
    } else {
        // A lost terminal chunk leaves its utterance unfinished and blocks
        // every later chunk of the speaker behind it, so end it here.
        if (newest != nullptr && !newest->ended) {
            newest->ended = true;
        }

        voice_utterance created;
        created.id = utterance;
        created.samples = chunk.samples;
        created.sample_rate = chunk.sample_rate;
        created.source_scene = source_scene;
        created.source_indoor_echo = source_indoor_echo;

        created.source_position = {source_position[0], source_position[1],
                                   source_position[2]};

        created.target = compute_voice_gains(
            created.source_position, state.listener_position,
            state.listener_yaw, state.voice_volume);

        created.ended = last;
        channel->utterances.push_back(std::move(created));
    }
}

void append_dry_voice(audio_state &state, const clip &chunk,
                      const void *owner) {
    if (chunk.samples.empty() || chunk.sample_rate <= 0) {
        return;
    }

    voice_utterance created;

    created.samples = chunk.samples;
    created.sample_rate = chunk.sample_rate;
    created.dry = true;
    created.ended = true;

    const state_guard guard = lock_state(state);

    if (state.stream == nullptr) {
        return;
    }

    const float gain = std::sqrt(0.5f) * state.voice_volume;

    created.target = {gain, gain};
    created.gain_left = gain;
    created.gain_right = gain;

    voice_channel *channel = nullptr;

    for (voice_channel &candidate : state.channels) {
        if (candidate.speaker == 0 && candidate.owner == owner) {
            channel = &candidate;
            break;
        }
    }

    if (channel == nullptr) {
        state.channels.push_back({0, owner, {}});
        channel = &state.channels.back();
    }

    channel->utterances.push_back(std::move(created));
}

void stop_voices(audio_state &state, const void *owner) {
    const state_guard guard = lock_state(state);

    if (owner == nullptr) {
        state.channels.clear();
        state.reverb.reset();

        return;
    }

    state.channels.erase(std::remove_if(state.channels.begin(),
                                        state.channels.end(),
                                        [owner](const voice_channel &channel) {
                                            return channel.owner == owner;
                                        }),

                         state.channels.end());

    if (state.channels.empty()) {
        state.reverb.reset();
    }
}

void mix_voices(audio_state &state, float *buffer, std::size_t frames) {
    for (voice_channel &channel : state.channels) {
        for (voice_utterance &utterance : channel.utterances) {
            if (utterance.dry) {
                const float gain = std::sqrt(0.5f) * state.voice_volume;
                utterance.target = {gain, gain};
                continue;
            }

            utterance.target = compute_voice_gains(
                utterance.source_position, state.listener_position,
                state.listener_yaw, state.voice_volume);
        }
    }

    for (std::size_t frame = 0; frame < frames; ++frame) {
        float *destination =
            buffer + frame * static_cast<std::size_t>(audio_channels);

        for (voice_channel &channel : state.channels) {
            render_voice_frame(state, channel, destination);
        }

        state.reverb.frame(destination[0], destination[1]);
    }
}

} // namespace audio_detail

} // namespace manotete::engine::media
