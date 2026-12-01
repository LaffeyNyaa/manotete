#include "audio_state.h"

#include <cstddef>
#include <vector>

#include <SDL3/SDL.h>

namespace mano::engine::media::audio_detail {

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
    buffer.assign(frames * static_cast<std::size_t>(audio_channels), 0.0f);

    SDL_LockMutex(state->lock);

    mix_voices(*state, buffer.data(), frames);
    mix_music(*state, buffer.data(), frames);

    SDL_UnlockMutex(state->lock);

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
