#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/media/audio_codec.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t stereo_channels = 2U;

struct drmp3_closer {
    void operator()(drmp3 *decoder) const { drmp3_uninit(decoder); }
};

/// Interleaved left/right floats and the rate those samples were decoded at.
struct decoded_mp3 {
    std::vector<float> samples;
    int rate = 0;
};

/// Decodes all frames through the platform file layer, which handles non-ASCII
/// paths on Windows, and hands the bytes to dr_mp3 in memory. Mono frames
/// mirror their sample into both channels, so the stored layout is always
/// interleaved stereo.
decoded_mp3 decode_frames(const std::string &path) {
    const std::vector<std::uint8_t> data = platform::file::read(path);

    if (data.empty()) {
        throw std::runtime_error("cannot open " + path);
    }

    drmp3 source{};

    if (drmp3_init_memory(&source, data.data(), data.size(), nullptr) == 0) {
        throw std::runtime_error("cannot open " + path);
    }

    const std::unique_ptr<drmp3, drmp3_closer> owner{&source};

    decoded_mp3 result;
    result.rate = static_cast<int>(source.sampleRate);

    const std::size_t channels = source.channels;
    const std::size_t right = channels > 1 ? 1U : 0U;

    constexpr std::size_t chunk_frames = 4096U;
    std::vector<float> chunk(chunk_frames * channels);

    for (;;) {
        const auto got = static_cast<std::size_t>(
            drmp3_read_pcm_frames_f32(&source, chunk_frames, chunk.data()));

        if (got == 0) {
            break;
        }

        for (std::size_t frame = 0; frame < got; ++frame) {
            const std::size_t base = frame * channels;
            result.samples.push_back(chunk.at(base));
            result.samples.push_back(chunk.at(base + right));
        }

        if (got < chunk_frames) {
            break;
        }
    }

    if (result.samples.empty() || result.rate <= 0) {
        throw std::runtime_error("cannot read " + path);
    }

    return result;
}
} // namespace

namespace audio_detail {
std::vector<float> decode_mp3(const std::string &path, int target_rate,
                              int *out_rate) {
    decoded_mp3 decoded = decode_frames(path);

    if (target_rate > 0 && decoded.rate != target_rate) {
        decoded.samples = resample_interleaved(decoded.samples, stereo_channels,
                                               decoded.rate, target_rate);

        decoded.rate = target_rate;
    }

    std::vector<float> samples = downmix_stereo(decoded.samples);

    *out_rate = decoded.rate;
    return samples;
}

void stream_mp3_music(const std::shared_ptr<music_ring> &stream,
                      const std::string &path) {
    const std::vector<std::uint8_t> data = platform::file::read(path);

    if (data.empty()) {
        stream->failed.store(true, std::memory_order_release);
        stream->ended.store(true, std::memory_order_release);
        return;
    }

    drmp3 source{};

    if (drmp3_init_memory(&source, data.data(), data.size(), nullptr) == 0) {
        stream->failed.store(true, std::memory_order_release);
        stream->ended.store(true, std::memory_order_release);
        return;
    }

    const std::unique_ptr<drmp3, drmp3_closer> owner{&source};

    if (source.sampleRate == 0 || source.channels == 0) {
        stream->failed.store(true, std::memory_order_release);
        stream->ended.store(true, std::memory_order_release);
        return;
    }

    stream->sample_rate.store(static_cast<int>(source.sampleRate),
                              std::memory_order_release);

    const std::size_t channels = source.channels;
    const std::size_t right = channels > 1U ? 1U : 0U;
    constexpr std::size_t chunk_frames = 1024U;
    std::vector<float> chunk(chunk_frames * channels);
    std::vector<float> interleaved(chunk_frames * stereo_channels);
    std::uint64_t write = 0U;

    while (!stream->cancel.load(std::memory_order_acquire)) {
        const auto got = static_cast<std::size_t>(
            drmp3_read_pcm_frames_f32(&source, chunk_frames, chunk.data()));

        if (got == 0U) {
            if (stream->loop.load(std::memory_order_acquire)) {
                if (drmp3_seek_to_pcm_frame(&source, 0) == 0) {
                    stream->failed.store(true, std::memory_order_release);
                    stream->ended.store(true, std::memory_order_release);
                    break;
                }

                continue;
            }

            stream->ended.store(true, std::memory_order_release);
            break;
        }

        interleaved.resize(got * stereo_channels);

        for (std::size_t frame = 0; frame < got; ++frame) {
            const std::size_t base = frame * channels;
            interleaved.at(frame * stereo_channels) = chunk.at(base);

            interleaved.at((frame * stereo_channels) + 1U) =
                chunk.at(base + right);
        }

        write = write_music_frames(stream, std::span<const float>{interleaved},
                                   write);

        if (stream->cancel.load(std::memory_order_acquire)) {
            break;
        }
    }
}
} // namespace audio_detail

stereo_clip decode_mp3_stereo(const std::string &path, int sample_rate) {
    decoded_mp3 decoded = decode_frames(path);

    if (sample_rate > 0 && decoded.rate != sample_rate) {
        decoded.samples = audio_detail::resample_interleaved(
            decoded.samples, stereo_channels, decoded.rate, sample_rate);

        decoded.rate = sample_rate;
    }

    stereo_clip result;
    result.samples = std::move(decoded.samples);
    result.sample_rate = decoded.rate;
    return result;
}
} // namespace manotete::engine::media
