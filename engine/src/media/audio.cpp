#include "manotete/engine/media/audio.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_state.h"

namespace manotete::engine::media {
namespace {
constexpr int fallback_mix_frames = 4096;

/** Reserves the callback's mix buffer once, before the device can call it, so
    the callback never allocates. The stream callback counts frames in the
    stream's own rate, so a device buffer at another rate is converted. */
void reserve_mix_buffer(audio_detail::audio_state &state) {
    int frames = fallback_mix_frames;

    SDL_AudioSpec format{};

    const SDL_AudioDeviceID device = SDL_GetAudioStreamDevice(state.stream);

    if (!SDL_GetAudioDeviceFormat(device, &format, &frames) || frames <= 0) {
        frames = fallback_mix_frames;
    } else if (format.freq > 0 && format.freq != audio_detail::audio_rate) {
        frames = static_cast<int>((static_cast<long long>(frames) *
                                   audio_detail::audio_rate / format.freq) +
                                  1);
    }

    try {
        state.mix_buffer.assign(static_cast<std::size_t>(frames) *
                                    audio_detail::audio_channels,
                                0.0f);
    } catch (...) {
        state.mix_buffer.clear();
    }
}
} // namespace

struct audio::impl {
    audio_detail::audio_state state;
};

audio::audio() : impl_(std::make_unique<impl>()) {
    impl_->state.lock = SDL_CreateMutex();

    if (impl_->state.lock == nullptr) {
        // Every entry point locks this mutex, so stay silent instead of
        // crashing on a null lock.
        core::log_warning(i18n::key::logAudioInitFailed, SDL_GetError());
        return;
    }

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        core::log_warning(i18n::key::logAudioInitFailed, SDL_GetError());
        return;
    }

    const SDL_AudioSpec spec = {
        .format = SDL_AUDIO_F32,
        .channels = audio_detail::audio_channels,
        .freq = audio_detail::audio_rate,
    };

    impl_->state.stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                  audio_detail::mix_audio, &impl_->state);

    if (impl_->state.stream != nullptr) {
        reserve_mix_buffer(impl_->state);

        SDL_ResumeAudioStreamDevice(impl_->state.stream);

        const SDL_AudioDeviceID device =
            SDL_GetAudioStreamDevice(impl_->state.stream);

        const char *raw_name = SDL_GetAudioDeviceName(device);

        const std::string_view name = raw_name != nullptr
                                          ? std::string_view{raw_name}
                                          : std::string_view{};

        core::log_info(i18n::key::logAudioDevice, name,
                       audio_detail::audio_rate, audio_detail::audio_channels);
    } else {
        core::log_warning(i18n::key::logAudioNoDevice, SDL_GetError());
    }
}

audio::~audio() {
    audio_detail::stop_music(impl_->state, 0.0f);
    audio_detail::stop_voices(impl_->state, nullptr);

    // Stopping the music already cancelled those rings, so the decoders leave
    // within a poll tick; joining them here is what keeps a decoder from
    // writing a ring after the device, its stream and its lock are gone.
    impl_->state.music_decoders.join_all();

    if (impl_->state.stream != nullptr) {
        SDL_DestroyAudioStream(impl_->state.stream);
    }

    if (impl_->state.lock != nullptr) {
        SDL_DestroyMutex(impl_->state.lock);
    }
}

void audio::set_music_volume(float volume) {
    audio_detail::set_music_volume(impl_->state, volume);
}

void audio::set_voice_volume(float volume) {
    audio_detail::set_voice_volume(impl_->state, volume);
}

void audio::set_rule(voice_rule rule) {
    audio_detail::set_rule(impl_->state, std::move(rule));
}

void audio::set_listener(const voice_listener &listener) {
    audio_detail::set_listener(impl_->state, listener);
}

void audio::append_voice(std::uint32_t speaker, std::uint32_t utterance,
                         const clip &chunk, const voice_pose &source, bool last,
                         const void *owner) {
    audio_detail::append_voice(impl_->state,
                               {.speaker = speaker, .utterance = utterance},
                               chunk, source, last, owner);
}

void audio::append_dry_voice(const clip &chunk, const void *owner) {
    audio_detail::append_dry_voice(impl_->state, chunk, owner);
}

void audio::stop_voices(const void *owner) {
    audio_detail::stop_voices(impl_->state, owner);
}

void audio::play_music(const std::string &path, float gain, bool loop,
                       float fade_seconds) {
    audio_detail::play_music(impl_->state, path, gain, loop, fade_seconds);
}

void audio::stop_music(float fade_seconds) {
    audio_detail::stop_music(impl_->state, fade_seconds);
}

void audio::set_music_loop(bool loop) {
    audio_detail::set_music_loop(impl_->state, loop);
}

bool audio::music_ended() {
    return audio_detail::take_music_ended(impl_->state);
}

bool audio::music_active() const {
    return audio_detail::music_active(impl_->state);
}

bool audio::music_failed() {
    return audio_detail::take_music_failed(impl_->state);
}
} // namespace manotete::engine::media
