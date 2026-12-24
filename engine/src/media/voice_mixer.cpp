#include "manotete/engine/media/voice_mixer.h"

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

#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/state_guard.h"
#include "manotete/engine/media/voice_reverb.h"

namespace manotete::engine::media {
namespace {
using audio_detail::voice_gain_smoothing;
using audio_detail::voice_utterance;

/// What one utterance should sound like this mix frame. The rule answers with
/// gains at unit volume, so the mixer applies its own Voice volume here and a
/// volume change never reruns the rule. With no rule installed the mixer cannot
/// know where anything is, so a voice still sounds centered at the listener and
/// dry rather than falling silent.
voice_acoustics acoustic_for(const voice_rule &rule, float volume,
                             const voice_pose &source,
                             const voice_listener &listener) {
    voice_acoustics acoustics;

    if (rule != nullptr) {
        acoustics = rule(source, listener);
    } else {
        const float centre = std::sqrt(0.5F);

        acoustics = voice_acoustics{
            .gains = {.left = centre, .right = centre},
            .send = reverb_send::Dry,
        };
    }

    acoustics.gains.left *= volume;
    acoustics.gains.right *= volume;

    return acoustics;
}
} // namespace

struct voice_mixer::impl {
    explicit impl(SDL_Mutex *mutex) : lock(mutex) {}

    SDL_Mutex *lock;
    std::deque<audio_detail::voice_channel> channels;
    voice_listener listener;
    voice_rule rule;
    float volume = 1.0F;
    voice_reverb reverb;

    bool render_voice_frame(audio_detail::voice_channel &channel,
                            std::span<float> destination);

    void append_voice(const audio_detail::voice_identity &identity,
                      const clip &chunk, const voice_pose &source, bool last,
                      const void *owner);

    void append_dry_voice(const clip &chunk, const void *owner);
    void stop_voices(const void *owner);
    void set_rule(voice_rule new_rule);
    void set_listener(const voice_listener &new_listener);
    void set_volume(float value);
    void mix(float *buffer, std::size_t frames);
};

bool voice_mixer::impl::render_voice_frame(audio_detail::voice_channel &channel,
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
                             static_cast<double>(audio_detail::audio_rate);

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
            reverb.send(sample, mode, utterance.filter, mono_gain);

        destination.front() += mixed * utterance.gain_left;
        destination.subspan(1).front() += mixed * utterance.gain_right;

        if (closing) {
            channel.utterances.pop_front();
        }

        return true;
    }

    return false;
}

void voice_mixer::impl::append_voice(
    const audio_detail::voice_identity &identity, const clip &chunk,
    const voice_pose &source, bool last, const void *owner) {
    if ((!chunk.samples.empty() && chunk.sample_rate <= 0) ||
        (chunk.samples.empty() && !last)) {
        return;
    }

    const state_guard guard{lock};

    const auto found = std::ranges::find_if(
        channels,
        [identity, owner](const audio_detail::voice_channel &candidate) {
            return candidate.speaker == identity.speaker &&
                   candidate.owner == owner;
        });

    audio_detail::voice_channel *channel =
        found != channels.end() ? &*found : nullptr;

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
        channels.emplace_back();
        channel = &channels.back();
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
            acoustic_for(rule, volume, source, listener);

        created.target = acoustics.gains;
        created.send = acoustics.send;
        created.ended = last;
        channel->utterances.push_back(std::move(created));
    }
}

void voice_mixer::impl::append_dry_voice(const clip &chunk, const void *owner) {
    if (chunk.samples.empty() || chunk.sample_rate <= 0) {
        return;
    }

    voice_utterance created;

    created.samples = chunk.samples;
    created.sample_rate = chunk.sample_rate;
    created.dry = true;
    created.ended = true;

    const state_guard guard{lock};

    const float gain = std::sqrt(0.5F) * volume;

    created.target = {.left = gain, .right = gain};
    created.gain_left = gain;
    created.gain_right = gain;

    const auto found = std::ranges::find_if(
        channels, [owner](const audio_detail::voice_channel &candidate) {
            return candidate.speaker == 0 && candidate.owner == owner;
        });

    audio_detail::voice_channel *channel =
        found != channels.end() ? &*found : nullptr;

    if (channel == nullptr) {
        channels.emplace_back();
        channel = &channels.back();
        channel->owner = owner;
    }

    channel->utterances.push_back(std::move(created));
}

void voice_mixer::impl::stop_voices(const void *owner) {
    const state_guard guard{lock};

    if (owner == nullptr) {
        channels.clear();
        reverb.reset();
        return;
    }

    std::erase_if(channels,
                  [owner](const audio_detail::voice_channel &channel) {
                      return channel.owner == owner;
                  });

    if (channels.empty()) {
        reverb.reset();
    }
}

void voice_mixer::impl::set_rule(voice_rule new_rule) {
    const state_guard guard{lock};
    rule = std::move(new_rule);
}

void voice_mixer::impl::set_listener(const voice_listener &new_listener) {
    const state_guard guard{lock};
    listener = new_listener;
}

void voice_mixer::impl::set_volume(float value) {
    const state_guard guard{lock};
    volume = SDL_clamp(value, 0.0F, 1.0F);
}

void voice_mixer::impl::mix(float *buffer, std::size_t frames) {
    const voice_listener snapshot = listener;

    for (audio_detail::voice_channel &channel : channels) {
        for (voice_utterance &utterance : channel.utterances) {
            if (utterance.dry) {
                const float gain = std::sqrt(0.5F) * volume;
                utterance.target = {.left = gain, .right = gain};
                continue;
            }

            const voice_pose source = {
                .position = utterance.source_position,
                .context = utterance.source_context,
            };

            const voice_acoustics acoustics =
                acoustic_for(rule, volume, source, snapshot);

            utterance.target = acoustics.gains;
            utterance.send = acoustics.send;
        }
    }

    const std::span<float> cells{
        buffer,
        frames * static_cast<std::size_t>(audio_detail::audio_channels)};

    const auto stride = static_cast<std::size_t>(audio_detail::audio_channels);

    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::span<float> destination =
            cells.subspan(frame * stride, stride);

        for (audio_detail::voice_channel &channel : channels) {
            render_voice_frame(channel, destination);
        }

        reverb.frame({
            .left = &destination.front(),
            .right = &destination.subspan(1).front(),
        });
    }
}

voice_mixer::voice_mixer(SDL_Mutex *lock)
    : impl_(std::make_unique<impl>(lock)) {}

voice_mixer::~voice_mixer() = default;

void voice_mixer::append_voice(const audio_detail::voice_identity &identity,
                               const clip &chunk, const voice_pose &source,
                               bool last, const void *owner) {
    impl_->append_voice(identity, chunk, source, last, owner);
}

void voice_mixer::append_dry_voice(const clip &chunk, const void *owner) {
    impl_->append_dry_voice(chunk, owner);
}

void voice_mixer::stop_voices(const void *owner) { impl_->stop_voices(owner); }

void voice_mixer::set_rule(voice_rule rule) {
    impl_->set_rule(std::move(rule));
}

void voice_mixer::set_listener(const voice_listener &listener) {
    impl_->set_listener(listener);
}

void voice_mixer::set_volume(float volume) { impl_->set_volume(volume); }

void voice_mixer::mix(float *buffer, std::size_t frames) {
    impl_->mix(buffer, frames);
}

const std::deque<audio_detail::voice_channel> &voice_mixer::channels() const {
    return impl_->channels;
}
} // namespace manotete::engine::media
