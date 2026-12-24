#include "manotete/engine/media/audio_mixer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/music_player.h"
#include "manotete/engine/media/voice_mixer.h"

namespace manotete::engine::media {
namespace {
constexpr int fallback_mix_frames = 4096;
} // namespace

struct audio_mixer::impl {
    SDL_AudioStream *stream = nullptr;
    SDL_Mutex *lock = nullptr;
    std::vector<float> mix_buffer;
    music_player music;
    voice_mixer voices;

    impl() : lock(SDL_CreateMutex()), music(lock), voices(lock) {}

    void reserve_mix_buffer();
    void on_device_callback(SDL_AudioStream *device, int additional_amount);
};

/// Reserves the callback's mix buffer once, before the device can call it, so
/// the callback never allocates. The stream callback counts frames in the
/// stream's own rate, so a device buffer at another rate is converted.
void audio_mixer::impl::reserve_mix_buffer() {
    int frames = fallback_mix_frames;

    SDL_AudioSpec format{};

    const SDL_AudioDeviceID device = SDL_GetAudioStreamDevice(stream);

    if (!SDL_GetAudioDeviceFormat(device, &format, &frames) || frames <= 0) {
        frames = fallback_mix_frames;
    } else if (format.freq > 0 && format.freq != audio_detail::audio_rate) {
        frames = static_cast<int>((static_cast<long long>(frames) *
                                   audio_detail::audio_rate / format.freq) +
                                  1);
    }

    try {
        mix_buffer.assign(static_cast<std::size_t>(frames) *
                              audio_detail::audio_channels,
                          0.0F);
    } catch (...) {
        mix_buffer.clear();
    }
}

void audio_mixer::impl::on_device_callback(SDL_AudioStream *device,
                                           int additional_amount) {
    std::size_t mixed = 0;

    try {
        if (additional_amount <= 0) {
            return;
        }

        const std::size_t frame_bytes =
            sizeof(float) *
            static_cast<std::size_t>(audio_detail::audio_channels);

        const std::size_t frames =
            static_cast<std::size_t>(additional_amount) / frame_bytes;

        if (frames == 0) {
            return;
        }

        float *buffer = mix_buffer.data();

        const std::size_t capacity =
            mix_buffer.size() /
            static_cast<std::size_t>(audio_detail::audio_channels);

        if (capacity == 0) {
            return;
        }

        while (mixed < frames) {
            const std::size_t chunk = std::min(frames - mixed, capacity);

            std::fill_n(
                buffer,
                chunk * static_cast<std::size_t>(audio_detail::audio_channels),
                0.0F);

            {
                const state_guard guard{lock};
                voices.mix(buffer, chunk);
                music.mix(buffer, chunk);
            }

            const std::span<float> channels{
                buffer,
                chunk * static_cast<std::size_t>(audio_detail::audio_channels)};

            for (float &sample : channels) {
                sample = SDL_clamp(sample, -1.0F, 1.0F);
            }

            SDL_PutAudioStreamData(device, buffer,
                                   static_cast<int>(chunk * frame_bytes));

            mixed += chunk;
        }
    } catch (...) {
        constexpr std::size_t frame_bytes =
            sizeof(float) *
            static_cast<std::size_t>(audio_detail::audio_channels);

        const std::size_t total =
            additional_amount > 0
                ? static_cast<std::size_t>(additional_amount) / frame_bytes
                : 0;

        if (mixed >= total) {
            return;
        }

        constexpr std::array<std::uint8_t, 1024> silence{};
        std::size_t remaining = (total - mixed) * frame_bytes;

        while (remaining > 0) {
            const std::size_t take = std::min(remaining, silence.size());

            SDL_PutAudioStreamData(device, silence.data(),
                                   static_cast<int>(take));

            remaining -= take;
        }
    }
}

audio_mixer::audio_mixer() : impl_(std::make_unique<impl>()) {}

audio_mixer::~audio_mixer() { close(); }

void audio_mixer::open() {
    if (impl_->lock == nullptr) {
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

    SDL_AudioStream *device =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                  audio_detail::mix_audio, this);

    if (device == nullptr) {
        core::log_warning(i18n::key::logAudioNoDevice, SDL_GetError());
        return;
    }

    set_stream(device);

    SDL_ResumeAudioStreamDevice(device);

    const SDL_AudioDeviceID id = SDL_GetAudioStreamDevice(device);
    const char *raw_name = SDL_GetAudioDeviceName(id);

    const std::string_view name =
        raw_name != nullptr ? std::string_view{raw_name} : std::string_view{};

    core::log_info(i18n::key::logAudioDevice, name, audio_detail::audio_rate,
                   audio_detail::audio_channels);
}

void audio_mixer::close() {
    if (impl_->stream == nullptr && impl_->lock == nullptr) {
        return;
    }

    stop_music(0.0F);
    stop_voices(nullptr);

    // Stopping the music already cancelled those rings, so the decoders leave
    // within a poll tick; joining them here is what keeps a decoder from
    // writing a ring after the device, its stream and its lock are gone.
    impl_->music.join_decoders();

    if (impl_->stream != nullptr) {
        SDL_DestroyAudioStream(impl_->stream);
        impl_->stream = nullptr;
    }

    if (impl_->lock != nullptr) {
        SDL_DestroyMutex(impl_->lock);
        impl_->lock = nullptr;
    }
}

void audio_mixer::set_stream(SDL_AudioStream *stream) {
    impl_->stream = stream;
    impl_->reserve_mix_buffer();
}

void audio_mixer::reserve_mix_buffer() { impl_->reserve_mix_buffer(); }

void audio_mixer::on_device_callback(SDL_AudioStream *stream,
                                     int additional_amount) {
    impl_->on_device_callback(stream, additional_amount);
}

state_guard audio_mixer::lock() { return state_guard{impl_->lock}; }

void audio_mixer::set_music_volume(float volume) {
    impl_->music.set_volume(volume);
}

void audio_mixer::play_music(const std::string &path, float gain, bool loop,
                             float fade_seconds) {
    if (impl_->stream == nullptr) {
        // Without a device the mixer never drains the ring, so a decode thread
        // would fill it and then poll forever; stay silent instead.
        return;
    }

    impl_->music.play(path, gain, loop, fade_seconds);
}

void audio_mixer::stop_music(float fade_seconds) {
    impl_->music.stop(fade_seconds);
}

void audio_mixer::set_music_loop(bool loop) { impl_->music.set_loop(loop); }

bool audio_mixer::music_active() const { return impl_->music.active(); }

bool audio_mixer::music_ended() { return impl_->music.take_ended(); }

bool audio_mixer::music_failed() { return impl_->music.take_failed(); }

void audio_mixer::set_voice_volume(float volume) {
    impl_->voices.set_volume(volume);
}

void audio_mixer::set_rule(voice_rule rule) {
    impl_->voices.set_rule(std::move(rule));
}

void audio_mixer::set_listener(const voice_listener &listener) {
    impl_->voices.set_listener(listener);
}

void audio_mixer::append_voice(const audio_detail::voice_identity &identity,
                               const clip &chunk, const voice_pose &source,
                               bool last, const void *owner) {
    if (impl_->stream == nullptr) {
        return;
    }

    impl_->voices.append_voice(identity, chunk, source, last, owner);
}

void audio_mixer::append_dry_voice(const clip &chunk, const void *owner) {
    if (impl_->stream == nullptr) {
        return;
    }

    impl_->voices.append_dry_voice(chunk, owner);
}

void audio_mixer::stop_voices(const void *owner) {
    impl_->voices.stop_voices(owner);
}

const std::deque<audio_detail::voice_channel> &
audio_mixer::voice_channels() const {
    return impl_->voices.channels();
}
} // namespace manotete::engine::media
