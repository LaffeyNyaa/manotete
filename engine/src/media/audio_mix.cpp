#include <algorithm>
#include <cstddef>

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

/** Signature is pinned by SDL_AudioStreamCallback: the adjacent int pair is
    part of the C ABI, so bundling it would break the registration. */
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                       int additional_amount, int total_amount) {
    static_cast<void>(total_amount);

    auto *state = static_cast<audio_state *>(userdata);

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

    float *buffer = state->mix_buffer.data();

    const std::size_t capacity =
        state->mix_buffer.size() / static_cast<std::size_t>(audio_channels);

    if (capacity == 0) {
        return;
    }

    std::size_t mixed = 0;

    while (mixed < frames) {
        const std::size_t chunk = std::min(frames - mixed, capacity);

        std::fill_n(buffer, chunk * static_cast<std::size_t>(audio_channels),
                    0.0f);

        {
            const state_guard guard = lock_state(*state);

            mix_voices(*state, buffer, chunk);
            mix_music(*state, buffer, chunk);
        }

        for (std::size_t frame = 0; frame < chunk; ++frame) {
            float *sample =
                buffer + (frame * static_cast<std::size_t>(audio_channels));

            sample[0] = SDL_clamp(sample[0], -1.0f, 1.0f);
            sample[1] = SDL_clamp(sample[1], -1.0f, 1.0f);
        }

        SDL_PutAudioStreamData(stream, buffer,
                               static_cast<int>(chunk * frame_bytes));

        mixed += chunk;
    }
}
} // namespace manotete::engine::media::audio_detail
