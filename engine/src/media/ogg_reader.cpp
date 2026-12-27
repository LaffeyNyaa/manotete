#include "manotete/engine/media/ogg_reader.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/ogg_stream.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t max_ogg_reserve_frames = 1U << 23U;

/// What one OGG file decodes to: its native rate and its decoded length.
struct ogg_stream_info {
    int rate = 0;
    std::size_t frames = 0;
};

/// One decoded stereo block's channel planes; bundled so a consumer can never
/// receive the two same-typed plane pointers swapped.
struct ogg_planes {
    const float *left = nullptr;
    const float *right = nullptr;
};

/// @throws std::runtime_error on failure.
template <typename consumer_type>
ogg_stream_info read_stereo(const std::string &path,
                            std::size_t *reserve_frames,
                            consumer_type &&consume) {
    consumer_type sink = std::forward<consumer_type>(consume);
    ogg_stream stream(path);

    const int channels = stream.channels();
    const int rate = stream.sample_rate();

    if (channels <= 0 || rate <= 0) {
        throw std::runtime_error("cannot read " + path);
    }

    const std::size_t right_channel = channels > 1 ? 1U : 0U;

    if (reserve_frames != nullptr) {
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
            ogg_planes{
                .left = rows.front(),
                .right = rows.subspan(right_channel, 1).front(),
            },
            count);

        frames += count;
    }

    if (frames == 0U) {
        throw std::runtime_error("cannot decode " + path);
    }

    return ogg_stream_info{.rate = rate, .frames = frames};
}
} // namespace

stereo_clip ogg_reader::decode_stereo(const std::string &path,
                                      int sample_rate) {
    std::size_t reserve_frames = 0U;
    std::vector<float> samples;

    const ogg_stream_info stream = read_stereo(
        path, &reserve_frames,
        [&](const ogg_planes &planes, std::size_t count) {
            if (reserve_frames > 0U &&
                samples.capacity() < reserve_frames * 2U) {
                samples.reserve(reserve_frames * 2U);
            }

            const std::span<const float> left{planes.left, count};

            const std::span<const float> right{planes.right, count};

            audio_codec::append_interleaved_stereo(samples, left, right);
        });

    int rate = stream.rate;

    audio_codec::resample_stereo_to(samples, rate, sample_rate);

    stereo_clip result;
    result.samples = std::move(samples);
    result.sample_rate = rate;
    return result;
}

float ogg_reader::loudness_gain(const std::string &path) {
    double sum = 0.0;
    std::size_t count = 0U;

    read_stereo(
        path, nullptr, [&](const ogg_planes &planes, std::size_t frames) {
            const std::span<const float> left{planes.left, frames};

            const std::span<const float> right{planes.right, frames};

            for (std::size_t frame = 0; frame < frames; ++frame) {
                const double left_value = left.subspan(frame, 1).front();
                const double right_value = right.subspan(frame, 1).front();
                sum += (left_value * left_value) + (right_value * right_value);
            }

            count += frames * 2U;
        });

    return gain_from_mean_square(sum / static_cast<double>(count));
}
} // namespace manotete::engine::media
