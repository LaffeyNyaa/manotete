#include "manotete/engine/media/audio_voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <ranges>
#include <span>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_state.h"

namespace manotete::engine::media {
namespace {
/// The int16 and float voice normalizers share this so their loudness rules
/// cannot drift apart.
float limit_voice_sample(float value) {
    constexpr float headroom = 1.0F - voice_clip_knee;

    const float magnitude = std::fabs(value);

    if (magnitude > voice_clip_knee) {
        const float sign = value < 0.0F ? -1.0F : 1.0F;
        const float excess = magnitude - voice_clip_knee;

        value = sign *
                (voice_clip_knee + (headroom * std::tanh(excess / headroom)));
    }

    return std::clamp(value, -1.0F, 1.0F);
}
} // namespace

float voice_loudness_gain(float rms) {
    const double mean = static_cast<double>(rms) * static_cast<double>(rms);
    return audio_detail::gain_from_mean_square(mean);
}

float pcm16_rms(const std::int16_t *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return 0.0F;
    }

    constexpr float scale = 32767.0F;
    const std::span<const std::int16_t> view{samples, count};
    double sum_squares = 0.0;

    for (const std::int16_t sample : view) {
        const float value = static_cast<float>(sample) / scale;
        sum_squares += static_cast<double>(value) * value;
    }

    return std::sqrt(
        static_cast<float>(sum_squares / static_cast<double>(count)));
}

void apply_loudness_gain(std::span<std::int16_t> samples, float gain) {
    constexpr float scale = 32767.0F;

    for (std::int16_t &sample : samples) {
        const float value =
            limit_voice_sample(static_cast<float>(sample) / scale * gain);

        sample = static_cast<std::int16_t>(value * scale);
    }
}

float normalize_voice_clip(std::int16_t *samples, std::size_t count) {
    const float rms = pcm16_rms(samples, count);

    if (rms <= voice_gate_rms) {
        return 1.0F;
    }

    const float gain = voice_loudness_gain(rms);
    apply_loudness_gain({samples, count}, gain);
    return gain;
}

void normalize_voice_clip(float *samples, std::size_t count) {
    if (samples == nullptr || count == 0U) {
        return;
    }

    double sum_squares = 0.0;
    const std::span<float> view{samples, count};

    for (const float value : view) {
        sum_squares += static_cast<double>(value) * value;
    }

    const float rms =
        std::sqrt(static_cast<float>(sum_squares / static_cast<double>(count)));

    if (rms <= voice_gate_rms) {
        return;
    }

    const float gain = voice_loudness_gain(rms);

    for (float &value : view) {
        value = limit_voice_sample(value * gain);
    }
}

namespace audio_detail {
namespace {
/// The listener the rule is asked about, taken from what the game last set.
voice_listener current_listener(const audio_state &state) {
    return voice_listener{
        .position = state.listener_position,
        .yaw = state.listener_yaw,
        .context = state.listener_context,
    };
}

/// What one utterance should sound like this mix frame. The rule answers with
/// gains at unit volume, so the mixer applies its own Voice volume here and a
/// volume change never reruns the rule. With no rule installed the mixer cannot
/// know where anything is, so a voice still sounds centered at the listener and
/// dry rather than falling silent.
voice_acoustics acoustic_for(const audio_state &state, const voice_pose &source,
                             const voice_listener &listener) {
    voice_acoustics acoustics;

    if (state.rule != nullptr) {
        acoustics = state.rule(source, listener);
    } else {
        const float centre = std::sqrt(0.5F);

        acoustics = voice_acoustics{
            .gains = {.left = centre, .right = centre},
            .send = reverb_send::Dry,
        };
    }

    acoustics.gains.left *= state.voice_volume;
    acoustics.gains.right *= state.voice_volume;

    return acoustics;
}

bool render_voice_frame(audio_state &state, voice_channel &channel,
                        std::span<float> destination) {
    while (!channel.utterances.empty()) {
        voice_utterance &utterance = channel.utterances.front();

        const std::size_t available = utterance.samples.size();

        const auto source_frame = static_cast<std::size_t>(utterance.position);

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

        float sample = 0.0F;
        bool closing = false;

        if (source_frame + 1U >= available) {
            sample = utterance.samples.at(source_frame);
            closing = true;
        } else {
            // Linear interpolation muffled speech resampled from below 48 kHz;
            // cubic is bit-identical at a 1:1 rate and fixes that case.
            const float s1 = utterance.samples.at(source_frame);
            const float s2 = utterance.samples.at(source_frame + 1U);

            const float s0 = source_frame > 0U
                                 ? utterance.samples.at(source_frame - 1U)
                                 : s1;

            const float s3 = source_frame + 2U < available
                                 ? utterance.samples.at(source_frame + 2U)
                                 : s2;

            const auto t = static_cast<float>(
                utterance.position - static_cast<double>(source_frame));

            const float t2 = t * t;
            const float t3 = t2 * t;

            sample =
                0.5F * ((2.0F * s1) + ((-s0 + s2) * t) +
                        (((2.0F * s0) - (5.0F * s1) + (4.0F * s2) - s3) * t2) +
                        ((-s0 + (3.0F * s1) - (3.0F * s2) + s3) * t3));
        }

        utterance.position += ratio;

        const reverb_send mode =
            utterance.dry ? reverb_send::Dry : utterance.send;

        const float mono_gain =
            0.5F * (utterance.gain_left + utterance.gain_right);

        const float mixed =
            state.reverb.send(sample, mode, utterance.filter, mono_gain);

        destination.front() += mixed * utterance.gain_left;
        destination.subspan(1).front() += mixed * utterance.gain_right;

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
    state.voice_volume = SDL_clamp(volume, 0.0F, 1.0F);
}

void set_rule(audio_state &state, voice_rule rule) {
    const state_guard guard = lock_state(state);
    state.rule = std::move(rule);
}

void set_listener(audio_state &state, const voice_listener &listener) {
    const state_guard guard = lock_state(state);

    state.listener_position = listener.position;
    state.listener_yaw = listener.yaw;
    state.listener_context = listener.context;
}

void append_voice(audio_state &state, const voice_identity &identity,
                  const clip &chunk, const voice_pose &source, bool last,
                  const void *owner) {
    if (state.stream == nullptr ||
        (!chunk.samples.empty() && chunk.sample_rate <= 0) ||
        (chunk.samples.empty() && !last)) {
        return;
    }

    const state_guard guard = lock_state(state);

    const auto found = std::ranges::find_if(
        state.channels, [identity, owner](const voice_channel &candidate) {
            return candidate.speaker == identity.speaker &&
                   candidate.owner == owner;
        });

    voice_channel *channel = found != state.channels.end() ? &*found : nullptr;

    if (chunk.samples.empty()) {
        if (channel != nullptr) {
            for (voice_utterance &queued : channel->utterances) {
                if (queued.id == identity.utterance) {
                    queued.ended = true;
                }
            }
        }

        return;
    }

    if (channel == nullptr) {
        state.channels.emplace_back();
        channel = &state.channels.back();
        channel->speaker = identity.speaker;
        channel->owner = owner;
    }

    voice_utterance *newest =
        channel->utterances.empty() ? nullptr : &channel->utterances.back();

    if (newest != nullptr && newest->id == identity.utterance &&
        !newest->ended) {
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
        created.id = identity.utterance;
        created.samples = chunk.samples;
        created.sample_rate = chunk.sample_rate;
        created.source_position = source.position;
        created.source_context = source.context;

        const voice_acoustics acoustics =
            acoustic_for(state, source, current_listener(state));

        created.target = acoustics.gains;
        created.send = acoustics.send;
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

    const float gain = std::sqrt(0.5F) * state.voice_volume;

    created.target = {.left = gain, .right = gain};
    created.gain_left = gain;
    created.gain_right = gain;

    const auto found = std::ranges::find_if(
        state.channels, [owner](const voice_channel &candidate) {
            return candidate.speaker == 0 && candidate.owner == owner;
        });

    voice_channel *channel = found != state.channels.end() ? &*found : nullptr;

    if (channel == nullptr) {
        state.channels.emplace_back();
        channel = &state.channels.back();
        channel->owner = owner;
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

    std::erase_if(state.channels, [owner](const voice_channel &channel) {
        return channel.owner == owner;
    });

    if (state.channels.empty()) {
        state.reverb.reset();
    }
}

void mix_voices(audio_state &state, float *buffer, std::size_t frames) {
    const voice_listener listener = current_listener(state);

    for (voice_channel &channel : state.channels) {
        for (voice_utterance &utterance : channel.utterances) {
            if (utterance.dry) {
                const float gain = std::sqrt(0.5F) * state.voice_volume;
                utterance.target = {.left = gain, .right = gain};
                continue;
            }

            const voice_pose source = {
                .position = utterance.source_position,
                .context = utterance.source_context,
            };

            const voice_acoustics acoustics =
                acoustic_for(state, source, listener);

            utterance.target = acoustics.gains;
            utterance.send = acoustics.send;
        }
    }

    const std::span<float> cells{
        buffer, frames * static_cast<std::size_t>(audio_channels)};

    const auto stride = static_cast<std::size_t>(audio_channels);

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::span<float> destination =
            cells.subspan(frame * stride, stride);

        for (voice_channel &channel : state.channels) {
            render_voice_frame(state, channel, destination);
        }

        state.reverb.frame({
            .left = &destination.front(),
            .right = &destination.subspan(1).front(),
        });
    }
}
} // namespace audio_detail
} // namespace manotete::engine::media
