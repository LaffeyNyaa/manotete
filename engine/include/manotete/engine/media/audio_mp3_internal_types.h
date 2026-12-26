#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_MP3_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_MP3_INTERNAL_TYPES_H

#include <vector>

namespace manotete::engine::media {
/// Interleaved left/right floats and the rate those samples were decoded at.
struct decoded_mp3 {
    std::vector<float> samples;
    int rate = 0;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_MP3_INTERNAL_TYPES_H
