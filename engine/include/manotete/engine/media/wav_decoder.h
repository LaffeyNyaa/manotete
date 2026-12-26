#ifndef MANOTETE_ENGINE_MEDIA_WAV_DECODER_H
#define MANOTETE_ENGINE_MEDIA_WAV_DECODER_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/io_stream_closer.h"

namespace manotete::engine::media::detail {
/// Decodes a whole WAV blob into mono floats by averaging every channel of each
/// frame, so the caller divides by nothing.
struct wav_decoder {
    /// Releases the decoded PCM buffer SDL_LoadWAV_IO hands out.
    struct wav_buffer_closer {
        /// @param buffer Buffer to free.
        void operator()(std::uint8_t *buffer) const;
    };

    /// @param data Whole WAV file contents.
    /// @param size Byte count of `data`.
    /// @param out_rate Receives the WAV's own sample rate.
    /// @return Mono samples on the -1..1 scale.
    /// @throws std::runtime_error when the blob cannot be opened, decoded, or
    /// carries a sample format this decoder does not accept.
    static std::vector<float> decode(const void *data, std::size_t size,
                                     int *out_rate);
};
} // namespace manotete::engine::media::detail

#endif // MANOTETE_ENGINE_MEDIA_WAV_DECODER_H
