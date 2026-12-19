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
#include <lame/lame.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
constexpr std::size_t stereo_channels = 2U;

struct lame_closer {
    void operator()(lame_global_flags *flags) const { lame_close(flags); }
};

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

void encode_mp3(const std::string &path, const float *samples,
                std::size_t frame_count, int sample_rate) {
    if (samples == nullptr || frame_count == 0 || sample_rate <= 0) {
        throw std::runtime_error("invalid mp3 input");
    }

    const std::unique_ptr<lame_global_flags, lame_closer> flags(lame_init());

    if (flags == nullptr) {
        throw std::runtime_error("cannot initialize the mp3 encoder");
    }

    lame_set_in_samplerate(flags.get(), sample_rate);
    lame_set_num_channels(flags.get(), 1);
    lame_set_brate(flags.get(), 128);
    lame_set_quality(flags.get(), 2);
    lame_set_VBR(flags.get(), vbr_off);

    if (lame_init_params(flags.get()) < 0) {
        throw std::runtime_error("cannot configure the mp3 encoder");
    }

    const std::size_t capacity = (frame_count * 2) + 16384;
    std::vector<unsigned char> output(capacity);
    const std::span<const float> view{samples, frame_count};
    const std::span<unsigned char> out{output};

    std::size_t written = 0;
    const std::size_t chunk = 4096;

    for (std::size_t offset = 0; offset < frame_count; offset += chunk) {
        const std::size_t remaining = frame_count - offset;

        const int count =
            static_cast<int>(remaining < chunk ? remaining : chunk);

        // lame_encode_buffer_float wants the -32768..32767 range and turned the
        // normalized samples into digitally silent voice.
        const int encoded = lame_encode_buffer_ieee_float(
            flags.get(), view.subspan(offset).data(),
            view.subspan(offset).data(), count, out.subspan(written).data(),
            static_cast<int>(capacity - written));

        if (encoded < 0) {
            throw std::runtime_error("mp3 encoding failed");
        }

        written += static_cast<std::size_t>(encoded);
    }

    const int flushed =
        lame_encode_flush(flags.get(), out.subspan(written).data(),
                          static_cast<int>(capacity - written));

    if (flushed < 0) {
        throw std::runtime_error("mp3 encoding failed");
    }

    written += static_cast<std::size_t>(flushed);

    if (!platform::file::write(path, output.data(), written)) {
        throw std::runtime_error("failed to write " + path);
    }
}
} // namespace manotete::engine::media
