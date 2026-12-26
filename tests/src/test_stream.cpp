#include "manotete/tests/test_stream.h"

#include <SDL3/SDL.h>

namespace manotete::tests {
test_stream::test_stream() {
    const SDL_AudioSpec spec = {
        .format = SDL_AUDIO_F32,
        .channels = 2,
        .freq = 48000,
    };

    handle_ = SDL_CreateAudioStream(&spec, &spec);
}

test_stream::~test_stream() {
    if (handle_ != nullptr) {
        SDL_DestroyAudioStream(handle_);
    }
}

SDL_AudioStream *test_stream::release() {
    SDL_AudioStream *owned = handle_;
    handle_ = nullptr;
    return owned;
}
} // namespace manotete::tests
