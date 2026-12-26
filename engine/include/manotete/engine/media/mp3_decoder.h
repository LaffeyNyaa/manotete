#ifndef MANOTETE_ENGINE_MEDIA_MP3_DECODER_H
#define MANOTETE_ENGINE_MEDIA_MP3_DECODER_H

#include <string>

#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/media/audio_mp3_internal_types.h"

namespace manotete::engine::media::detail {
/// Decodes a whole MP3 file into interleaved stereo frames.
struct mp3_decoder {
    /// Releases a dr_mp3 decoder on every exit path.
    struct drmp3_closer {
        /// @param decoder Decoder to uninitialise.
        void operator()(drmp3 *decoder) const;
    };

    /// Reads through the platform file layer, which handles non-ASCII paths on
    /// Windows, and hands the bytes to dr_mp3 in memory. Mono frames mirror
    /// their sample into both channels, so the stored layout is always
    /// interleaved stereo.
    /// @param path File to decode.
    /// @return Interleaved stereo samples and the rate they were decoded at.
    /// @throws std::runtime_error when the file cannot be opened or read.
    /// @throws std::bad_alloc when a container or string grows.
    static decoded_mp3 decode_frames(const std::string &path);
};
} // namespace manotete::engine::media::detail

#endif // MANOTETE_ENGINE_MEDIA_MP3_DECODER_H
