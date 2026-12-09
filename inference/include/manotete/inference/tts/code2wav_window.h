#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {

/**
 * Walks group major codes in decoder windows and appends each window's PCM, so
 * the host and device decoders share one window split. `decode_window` fills
 * frames * samples_per_frame samples.
 */
template <typename decode_window_fn>
int decode_windows(const std::int32_t *codes_group_major, int frame_count,
                   float *out_pcm, decode_window_fn decode_window) {
    std::array<std::int32_t, codebooks * window_frames> padded{};

    std::vector<float> window_pcm(static_cast<std::size_t>(window_frames) *
                                  samples_per_frame);

    std::size_t written = 0;

    for (int start = 0; start < frame_count; start += window_frames) {
        int frames = frame_count - start;

        if (frames > window_frames) {
            frames = window_frames;
        }

        padded.fill(0);

        for (int g = 0; g < codebooks; ++g) {
            std::memcpy(
                padded.data() + static_cast<std::size_t>(g) * window_frames,
                codes_group_major + static_cast<std::size_t>(g) * frame_count +
                    start,
                static_cast<std::size_t>(frames) * sizeof(std::int32_t));
        }

        if (decode_window(padded.data(), frames, window_pcm.data()) != 0) {
            return -1;
        }

        std::memcpy(out_pcm + written, window_pcm.data(),
                    static_cast<std::size_t>(frames) * samples_per_frame *
                        sizeof(float));

        written += static_cast<std::size_t>(frames) * samples_per_frame;
    }

    return 0;
}

} // namespace manotete::inference::tts
