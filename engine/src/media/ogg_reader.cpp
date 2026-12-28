#include "manotete/engine/media/ogg_reader.h"

#include <cstddef>
#include <cstdint>
#include <optional>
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
stereo_clip ogg_reader::decode_stereo(const std::string &path,
                                      int sample_rate) {
    std::optional<std::size_t> reserve_frames = 0U;
    std::vector<float> samples;

    const stereo_info stream = read_stereo(
        path, reserve_frames,
        [&](const stereo_planes &planes, std::size_t count) {
            if (reserve_frames.value() > 0U &&
                samples.capacity() < reserve_frames.value() * 2U) {
                samples.reserve(reserve_frames.value() * 2U);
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

    std::optional<std::size_t> reserve_frames;

    read_stereo(
        path, reserve_frames,
        [&](const stereo_planes &planes, std::size_t frames) {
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
