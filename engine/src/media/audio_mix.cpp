#include "mano/engine/media/audio_state.h"

#include <cstddef>
#include <vector>

#include <SDL3/SDL.h>

namespace mano::engine::media::audio_detail {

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

void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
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

    std::vector<float> &buffer = state->mix_buffer;

    try {
        buffer.assign(frames * static_cast<std::size_t>(audio_channels), 0.0f);
    } catch (...) {
        // Allocation must not escape the device callback; one underrun block
        // is better than terminating the process.
        return;
    }

    {
        const state_guard guard = lock_state(*state);

        mix_voices(*state, buffer.data(), frames);
        mix_music(*state, buffer.data(), frames);
    }

    for (std::size_t frame = 0; frame < frames; ++frame) {
        float *sample =
            buffer.data() + frame * static_cast<std::size_t>(audio_channels);

        sample[0] = SDL_clamp(sample[0], -1.0f, 1.0f);
        sample[1] = SDL_clamp(sample[1], -1.0f, 1.0f);
    }

    SDL_PutAudioStreamData(stream, buffer.data(),
                           static_cast<int>(frames * frame_bytes));
}

} // namespace mano::engine::media::audio_detail
