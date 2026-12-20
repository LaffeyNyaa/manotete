#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio_state.h"

namespace manotete::engine::media::audio_detail {
state_guard::~state_guard() {
    if (lock != nullptr) {
        SDL_UnlockMutex(lock);
    }
}

state_guard lock_state(audio_state &state) {
    if (state.lock == nullptr) {
        return state_guard{nullptr};
    }

    SDL_LockMutex(state.lock);

    return state_guard{state.lock};
}

void mix_frames(audio_state &state, SDL_AudioStream *stream,
                int additional_amount, std::size_t &mixed_output) {
    if (additional_amount <= 0) {
        return;
    }

    const std::size_t frame_bytes =
        sizeof(float) * static_cast<std::size_t>(audio_channels);

    const std::size_t frames =
        static_cast<std::size_t>(additional_amount) / frame_bytes;

    if (frames == 0) {
        return;
    }

    float *buffer = state.mix_buffer.data();

    const std::size_t capacity =
        state.mix_buffer.size() / static_cast<std::size_t>(audio_channels);

    if (capacity == 0) {
        return;
    }

    while (mixed_output < frames) {
        const std::size_t chunk = std::min(frames - mixed_output, capacity);

        std::fill_n(buffer, chunk * static_cast<std::size_t>(audio_channels),
                    0.0F);

        {
            const state_guard guard = lock_state(state);
            mix_voices(state, buffer, chunk);
            mix_music(state, buffer, chunk);
        }

        const std::span<float> channels{
            buffer, chunk * static_cast<std::size_t>(audio_channels)};

        for (float &sample : channels) {
            sample = SDL_clamp(sample, -1.0F, 1.0F);
        }

        SDL_PutAudioStreamData(stream, buffer,
                               static_cast<int>(chunk * frame_bytes));

        mixed_output += chunk;
    }
}

/// Signature is pinned by SDL_AudioStreamCallback: the adjacent int pair is
/// part of the C ABI, so bundling it would break the registration.
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                       int additional_amount, int total_amount) {
    static_cast<void>(total_amount);

    std::size_t mixed = 0;

    try {
        mix_frames(*static_cast<audio_state *>(userdata), stream,
                   additional_amount, mixed);
    } catch (...) {
        constexpr std::size_t frame_bytes =
            sizeof(float) * static_cast<std::size_t>(audio_channels);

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

            SDL_PutAudioStreamData(stream, silence.data(),
                                   static_cast<int>(take));

            remaining -= take;
        }
    }
}
} // namespace manotete::engine::media::audio_detail
