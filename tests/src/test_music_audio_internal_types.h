#ifndef MANOTETE_TESTS_TEST_MUSIC_AUDIO_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_MUSIC_AUDIO_INTERNAL_TYPES_H

#include <cstddef>
#include <span>

namespace manotete::tests::detail {
/// The two tones of the fixture clip, bundled so one channel's frequency
/// cannot land in the other's slot at a call.
struct stereo_hz {
    double left = 0.0;
    double right = 0.0;
};

/// One channel of a sample buffer, bundled so a stereo and a mono clip cannot
/// be traded at a call.
struct sample_view {
    std::span<const float> samples;
    std::size_t step = 1U;
    std::size_t offset = 0U;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_MUSIC_AUDIO_INTERNAL_TYPES_H
