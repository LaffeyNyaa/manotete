#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/media/audio_codec.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/mp3_decoder.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t stereo_channels = 2U;
} // namespace

namespace audio_detail {
std::vector<float> audio_codec::decode_mp3(const std::string &path,
                                           int target_rate, int *out_rate) {
    decoded_mp3 decoded = detail::mp3_decoder::decode_frames(path);

    audio_detail::audio_codec::resample_stereo_to(decoded.samples, decoded.rate,
                                                  target_rate);

    std::vector<float> samples = downmix_stereo(decoded.samples);

    *out_rate = decoded.rate;
    return samples;
}

void audio_codec::stream_mp3_music(const std::shared_ptr<music_ring> &stream,
                                   const std::string &path) {
    const std::vector<std::uint8_t> data = platform::file::file_io::read(path);

    if (data.empty()) {
        audio_codec::fail_music_stream(stream);
        return;
    }

    drmp3 source{};

    if (drmp3_init_memory(&source, data.data(), data.size(), nullptr) == 0) {
        audio_codec::fail_music_stream(stream);
        return;
    }

    const std::unique_ptr<drmp3, detail::mp3_decoder::drmp3_closer> owner{
        &source};

    if (source.sampleRate == 0 || source.channels == 0) {
        audio_codec::fail_music_stream(stream);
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
                    audio_codec::fail_music_stream(stream);
                    break;
                }

                continue;
            }

            audio_codec::end_music_stream(stream);
            break;
        }

        interleaved.resize(got * stereo_channels);

        for (std::size_t frame = 0; frame < got; ++frame) {
            const std::size_t base = frame * channels;
            interleaved.at(frame * stereo_channels) = chunk.at(base);

            interleaved.at((frame * stereo_channels) + 1U) =
                chunk.at(base + right);
        }

        write = audio_codec::write_music_frames(
            stream, std::span<const float>{interleaved}, write);

        if (stream->cancel.load(std::memory_order_acquire)) {
            break;
        }
    }
}
} // namespace audio_detail

stereo_clip audio::decode_mp3_stereo(const std::string &path, int sample_rate) {
    decoded_mp3 decoded = detail::mp3_decoder::decode_frames(path);

    audio_detail::audio_codec::resample_stereo_to(decoded.samples, decoded.rate,
                                                  sample_rate);

    stereo_clip result;
    result.samples = std::move(decoded.samples);
    result.sample_rate = decoded.rate;
    return result;
}
} // namespace manotete::engine::media
