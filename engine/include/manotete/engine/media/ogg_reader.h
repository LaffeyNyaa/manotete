#ifndef MANOTETE_ENGINE_MEDIA_OGG_READER_H
#define MANOTETE_ENGINE_MEDIA_OGG_READER_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "manotete/engine/media/ogg_stream.h"
#include "manotete/engine/media/stereo_clip.h"

namespace manotete::engine::media {
/// The reading half of the OGG codec: it decodes one file block by block
/// through the memory-backed stream, so the buffer-everything decoder, the
/// loudness scan and the music streamer all read a file the same way.
class ogg_reader {
  public:
    /// The channel planes of one decoded block.
    struct stereo_planes {
        const float *left = nullptr;
        const float *right = nullptr;
    };

    /// Rate and decoded frame count of one streamed file.
    struct stereo_info {
        int rate = 0;
        std::size_t frames = 0;
    };

    /// Decodes `path` block by block and hands each block's planes and frame
    /// count to `consume`; `reserve_frames` receives a capped reservation hint
    /// when the header declares a total length.
    /// @throws std::runtime_error when the file cannot be opened or decoded.
    template <typename consumer_type>
    static stereo_info read_stereo(const std::string &path,
                                   std::optional<std::size_t> &reserve_frames,
                                   consumer_type &&consume) {
        consumer_type sink = std::forward<consumer_type>(consume);
        ogg_stream stream(path);

        const int channels = stream.channels();
        const int rate = stream.sample_rate();

        if (channels <= 0 || rate <= 0) {
            throw std::runtime_error("cannot read " + path);
        }

        const std::size_t right_channel = channels > 1 ? 1U : 0U;

        if (reserve_frames.has_value()) {
            const std::int64_t total = stream.frame_count();

            if (total > 0) {
                // An OGG header may declare any length; cap the upfront
                // reservation so a crafted file cannot force one huge
                // allocation. A longer track simply grows while it decodes.
                *reserve_frames = std::min(static_cast<std::size_t>(total),
                                           max_ogg_reserve_frames);
            }
        }

        std::size_t frames = 0;
        float **planes = nullptr;

        while (true) {
            const long read = stream.read(planes, 1024);

            if (read == 0) {
                break;
            }

            if (read < 0) {
                throw std::runtime_error("cannot decode " + path);
            }

            const auto count = static_cast<std::size_t>(read);

            const std::span<float *> rows{planes,
                                          static_cast<std::size_t>(channels)};

            sink(
                stereo_planes{
                    .left = rows.front(),
                    .right = rows.subspan(right_channel, 1).front(),
                },
                count);

            frames += count;
        }

        if (frames == 0U) {
            throw std::runtime_error("cannot decode " + path);
        }

        return stereo_info{.rate = rate, .frames = frames};
    }

    /// Decodes `path` to interleaved stereo at `sample_rate`, or at the file's
    /// native rate when the target is not positive.
    /// @throws std::runtime_error when the file cannot be opened or decoded.
    /// @throws std::bad_alloc when a container or string grows.
    static stereo_clip decode_stereo(const std::string &path, int sample_rate);

    /// Sums the squared samples of the whole file without buffering them, so a
    /// long track can be normalized without decoding it twice.
    /// @throws std::runtime_error when the file cannot be opened or decoded.
    static float loudness_gain(const std::string &path);

  private:
    static constexpr std::size_t max_ogg_reserve_frames = 1U << 23U;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_OGG_READER_H
