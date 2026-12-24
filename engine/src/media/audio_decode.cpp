#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
namespace {
struct io_stream_closer {
    void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
};

struct wav_buffer_closer {
    void operator()(std::uint8_t *buffer) const { SDL_free(buffer); }
};

/// SDL hands decoded PCM out as untyped bytes, so this is the one seam that
/// re-ties the buffer to the sample type the spec advertises. `downmix_wav`
/// averages every channel of each frame into one mono sample; `normalize`
/// lifts one raw sample into the float range the caller divides by the
/// channel count.
struct decode_helpers {
    template <typename sample_type>
    static const sample_type *pcm_view(const std::uint8_t *bytes) {
        return std::bit_cast<const sample_type *>(
            std::bit_cast<std::uintptr_t>(bytes));
    }

    template <typename sample_type, typename normalize_fn>
    static std::vector<float>
    downmix_wav(const std::uint8_t *data, std::size_t size,
                std::size_t channel_count, normalize_fn normalize) {
        const std::size_t frames = size / (sizeof(sample_type) * channel_count);

        std::vector<float> samples(frames);

        const std::span<const sample_type> source{
            pcm_view<sample_type>(data),
            frames * channel_count,
        };

        for (std::size_t frame = 0; frame < frames; ++frame) {
            float value = 0.0F;

            for (const sample_type cell :
                 source.subspan(frame * channel_count, channel_count)) {
                value += normalize(cell);
            }

            samples.at(frame) = value / static_cast<float>(channel_count);
        }

        return samples;
    }

    /// @throws std::runtime_error on failure.
    static std::vector<float> decode_wav(const void *data, std::size_t size,
                                         int *out_rate) {
        const std::unique_ptr<SDL_IOStream, io_stream_closer> io(
            SDL_IOFromConstMem(data, static_cast<int>(size)));

        if (io == nullptr) {
            throw std::runtime_error("cannot open wav data");
        }

        SDL_AudioSpec spec;
        std::uint8_t *decoded = nullptr;
        std::uint32_t wav_size = 0;

        const bool loaded =
            SDL_LoadWAV_IO(io.get(), false, &spec, &decoded, &wav_size);

        if (!loaded) {
            throw std::runtime_error("cannot decode wav data");
        }

        const std::unique_ptr<std::uint8_t, wav_buffer_closer> wav_data(
            decoded);

        if (spec.channels <= 0 || spec.freq <= 0) {
            throw std::runtime_error("unsupported wav format");
        }

        std::vector<float> samples;
        const auto channel_count = static_cast<std::size_t>(spec.channels);

        if (spec.format == SDL_AUDIO_F32) {
            samples =
                downmix_wav<float>(wav_data.get(), wav_size, channel_count,
                                   [](float cell) { return cell; });
        } else if (spec.format == SDL_AUDIO_S16) {
            samples = downmix_wav<std::int16_t>(
                wav_data.get(), wav_size, channel_count, [](std::int16_t cell) {
                    return static_cast<float>(cell) / 32768.0F;
                });
        } else if (spec.format == SDL_AUDIO_U8) {
            samples = downmix_wav<std::uint8_t>(
                wav_data.get(), wav_size, channel_count, [](std::uint8_t cell) {
                    return (static_cast<float>(cell) - 128.0F) / 128.0F;
                });
        }

        if (samples.empty()) {
            throw std::runtime_error("unsupported wav format");
        }

        *out_rate = spec.freq;
        return samples;
    }
};
} // namespace

clip audio::decode(const std::string &path) { return decode(path, 0); }

clip audio::decode(const std::string &path, int sample_rate) {
    int rate = 0;
    clip result;

    switch (audio_format_probe::detect(path)) {
    case audio_format::Mp3:
        result.samples =
            audio_detail::audio_codec::decode_mp3(path, sample_rate, &rate);

        break;

    case audio_format::Ogg: {
        const stereo_clip stereo = audio::decode_ogg_stereo(path, sample_rate);

        result.samples = audio_detail::downmix_stereo(stereo.samples);

        rate = stereo.sample_rate;
        break;
    }

    case audio_format::Wav: {
        const std::vector<std::uint8_t> data =
            platform::file::file_io::read(path);

        result.samples =
            decode_helpers::decode_wav(data.data(), data.size(), &rate);

        break;
    }

    case audio_format::Unknown: {
        if (platform::file::has_extension(path, "mp3")) {
            result.samples =
                audio_detail::audio_codec::decode_mp3(path, sample_rate, &rate);
        } else {
            const std::vector<std::uint8_t> data =
                platform::file::file_io::read(path);

            result.samples =
                decode_helpers::decode_wav(data.data(), data.size(), &rate);
        }

        break;
    }
    }

    if (sample_rate > 0 && rate != sample_rate) {
        result.samples = audio_detail::resample_interleaved(result.samples, 1U,
                                                            rate, sample_rate);

        rate = sample_rate;
    }

    result.sample_rate = rate;
    return result;
}

stereo_clip
audio_detail::audio_codec::decode_music_stereo(const std::string &path,
                                               int sample_rate) {
    const audio_format format = audio_format_probe::detect(path);

    if (format == audio_format::Ogg) {
        return audio::decode_ogg_stereo(path, sample_rate);
    }

    if (format == audio_format::Mp3) {
        return audio::decode_mp3_stereo(path, sample_rate);
    }

    throw std::runtime_error("unsupported music format");
}
} // namespace manotete::engine::media
