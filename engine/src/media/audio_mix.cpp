#include <SDL3/SDL.h>

#include "manotete/engine/media/audio_mixer.h"

namespace manotete::engine::media::audio_detail {
void SDLCALL mix_audio(void *userdata, SDL_AudioStream *stream,
                       // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                       int additional_amount, int total_amount) {
    static_cast<void>(total_amount);

    static_cast<audio_mixer *>(userdata)->on_device_callback(stream,
                                                             additional_amount);
}
} // namespace manotete::engine::media::audio_detail
