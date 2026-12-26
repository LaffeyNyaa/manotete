#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_PCM_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_PCM_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::engine::media {
/// The three numbers one conversion is described by: its channel count and the
/// input and output sample rates. Bundled because they only mean something
/// together, so a caller cannot hand the rate where the target rate belongs.
struct resample_request {
    std::size_t channels = 0;
    int rate = 0;
    int target_rate = 0;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_PCM_INTERNAL_TYPES_H
