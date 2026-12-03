#include "mano/engine/media/audio.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/media/audio_codec.h"
#include "mano/engine/media/audio_format.h"
#include "mano/engine/platform/file.h"

namespace mano::engine::media {

namespace {

struct io_stream_closer {
    void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
};

struct wav_buffer_closer {
    void operator()(std::uint8_t *buffer) const { SDL_free(buffer); }
};

std::vector<float> decode_wav(const void *data, std::size_t size,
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

    const std::unique_ptr<std::uint8_t[], wav_buffer_closer> wav_data(decoded);

    if (spec.channels <= 0 || spec.freq <= 0) {
        throw std::runtime_error("unsupported wav format");
    }

    std::vector<float> samples;

    if (spec.format == SDL_AUDIO_F32) {
        const std::size_t frames =
            wav_size /
            (sizeof(float) * static_cast<std::size_t>(spec.channels));

        samples.resize(frames);
        const float *source = reinterpret_cast<const float *>(wav_data.get());

        for (std::size_t frame = 0; frame < frames; ++frame) {
            float value = 0.0f;

            for (int channel = 0; channel < spec.channels; ++channel) {
                value +=
                    source[frame * static_cast<std::size_t>(spec.channels) +
                           static_cast<std::size_t>(channel)];
            }

            samples[frame] = value / static_cast<float>(spec.channels);
        }
    } else if (spec.format == SDL_AUDIO_S16) {
        const std::size_t frames =
            wav_size /
            (sizeof(std::int16_t) * static_cast<std::size_t>(spec.channels));

        samples.resize(frames);

        const std::int16_t *source =
            reinterpret_cast<const std::int16_t *>(wav_data.get());

        for (std::size_t frame = 0; frame < frames; ++frame) {
            float value = 0.0f;

            for (int channel = 0; channel < spec.channels; ++channel) {
                value += static_cast<float>(
                    source[frame * static_cast<std::size_t>(spec.channels) +
                           static_cast<std::size_t>(channel)]);
            }

            samples[frame] =
                value / static_cast<float>(spec.channels) / 32768.0f;
        }
    } else if (spec.format == SDL_AUDIO_U8) {
        const std::size_t frames =
            wav_size / static_cast<std::size_t>(spec.channels);

        samples.resize(frames);

        for (std::size_t frame = 0; frame < frames; ++frame) {
            float value = 0.0f;

            for (int channel = 0; channel < spec.channels; ++channel) {
                value += (static_cast<float>(
                             wav_data[frame * static_cast<std::size_t>(
                                                  spec.channels) +
                                      static_cast<std::size_t>(channel)] -
                             128.0f)) /
                         128.0f;
            }

            samples[frame] = value / static_cast<float>(spec.channels);
        }
    }

    if (samples.empty()) {
        throw std::runtime_error("unsupported wav format");
    }

    *out_rate = spec.freq;
    return samples;
}

std::vector<float> resample_mono(const std::vector<float> &samples, int rate,
                                 int target_rate) {
    if (samples.empty() || rate <= 0 || target_rate <= 0) {
        return samples;
    }

    const std::size_t count = static_cast<std::size_t>(
        static_cast<double>(samples.size()) * static_cast<double>(target_rate) /
        static_cast<double>(rate));

    if (count == 0) {
        return {};
    }

    const double step =
        static_cast<double>(rate) / static_cast<double>(target_rate);

    std::vector<float> out(count);

    for (std::size_t index = 0; index < count; ++index) {
        const double source = static_cast<double>(index) * step;
        const std::size_t first = static_cast<std::size_t>(source);

        const std::size_t second =
            first + 1 < samples.size() ? first + 1 : first;

        const double fraction = source - static_cast<double>(first);

        out[index] = static_cast<float>(samples[first] * (1.0 - fraction) +
                                        samples[second] * fraction);
    }

    return out;
}

} // namespace

clip decode(const std::string &path) { return decode(path, 0); }

clip decode(const std::string &path, int sample_rate) {
    int rate = 0;
    clip result;

    switch (detect_audio_format(path)) {
    case audio_format::Mp3:
        result.samples = audio_detail::decode_mp3(path, sample_rate, &rate);
        break;

    case audio_format::Ogg: {
        const stereo_clip stereo = decode_ogg_stereo(path, sample_rate);
        const std::size_t frames = stereo.frame_count();

        result.samples.resize(frames);

        for (std::size_t index = 0; index < frames; ++index) {
            result.samples[index] =
                (stereo.samples[index * 2U] + stereo.samples[index * 2U + 1U]) *
                0.5f;
        }

        rate = stereo.sample_rate;
        break;
    }

    case audio_format::Wav: {
        const std::vector<std::uint8_t> data = platform::file::read(path);
        result.samples = decode_wav(data.data(), data.size(), &rate);
        break;
    }

    case audio_format::Unknown: {
        if (platform::file::has_extension(path, "mp3")) {
            result.samples = audio_detail::decode_mp3(path, sample_rate, &rate);
        } else {
            const std::vector<std::uint8_t> data = platform::file::read(path);
            result.samples = decode_wav(data.data(), data.size(), &rate);
        }

        break;
    }
    }

    if (sample_rate > 0 && rate != sample_rate) {
        result.samples = resample_mono(result.samples, rate, sample_rate);
        rate = sample_rate;
    }

    result.sample_rate = rate;
    return result;
}

} // namespace mano::engine::media
