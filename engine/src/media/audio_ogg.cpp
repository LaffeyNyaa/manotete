#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/ogg_encoder.h"
#include "manotete/engine/media/ogg_reader.h"
#include "manotete/engine/media/ogg_stream.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
stereo_clip audio::decode_ogg_stereo(const std::string &path, int sample_rate) {
    return detail::ogg_reader::decode_stereo(path, sample_rate);
}

float audio::ogg_loudness_gain(const std::string &path) {
    return detail::ogg_reader::loudness_gain(path);
}

double audio::music_length_seconds(const std::string &path) {
    if (audio_format_probe::detect(path) == audio_format::Mp3) {
        try {
            const stereo_clip clip = audio::decode_mp3_stereo(path, 0);

            if (clip.sample_rate <= 0 || clip.frame_count() == 0U) {
                return 0.0;
            }

            return static_cast<double>(clip.frame_count()) /
                   static_cast<double>(clip.sample_rate);
        } catch (const std::exception &) {
            return 0.0;
        }
    }

    const std::unique_ptr<detail::ogg_stream> stream =
        detail::ogg_stream::open_or_null(path);

    if (stream == nullptr) {
        return 0.0;
    }

    const int rate = stream->sample_rate();

    if (rate <= 0) {
        return 0.0;
    }

    const std::int64_t frames = stream->frame_count();

    if (frames <= 0) {
        return 0.0;
    }

    return static_cast<double>(frames) / static_cast<double>(rate);
}

void audio::encode_ogg(const std::string &path, const stereo_clip &source,
                       unsigned int serial) {
    if (source.samples.empty() || source.sample_rate <= 0) {
        throw std::runtime_error("invalid ogg input");
    }

    detail::ogg_encoder encoder(source, serial);

    std::vector<unsigned char> output;

    encoder.write_headers(output);
    encoder.write_pcm(source, output);
    encoder.finish(output);

    if (!platform::file::file_io::write(path, output.data(), output.size())) {
        throw std::runtime_error("failed to write " + path);
    }
}

void audio::encode_ogg_mono(const std::string &path, const mono_pcm &source,
                            unsigned int serial) {
    if (source.samples.empty() || source.sample_rate <= 0) {
        throw std::runtime_error("invalid ogg input");
    }

    stereo_clip clip;
    clip.samples.resize(source.samples.size() * 2U);
    clip.sample_rate = source.sample_rate;

    for (std::size_t frame = 0; frame < source.samples.size(); ++frame) {
        const float value = source.samples.subspan(frame, 1U).front();
        clip.samples.at(frame * 2U) = value;
        clip.samples.at((frame * 2U) + 1U) = value;
    }

    audio::encode_ogg(path, clip, serial);
}

namespace audio_detail {
void audio_codec::stream_ogg_music(const std::shared_ptr<music_ring> &stream,
                                   const std::string &path) {
    const std::unique_ptr<detail::ogg_stream> decoded =
        detail::ogg_stream::open_or_null(path);

    if (decoded == nullptr) {
        audio_codec::fail_music_stream(stream);
        return;
    }

    const int channels = decoded->channels();
    const int rate = decoded->sample_rate();

    if (channels <= 0 || rate <= 0) {
        audio_codec::fail_music_stream(stream);
        return;
    }

    stream->sample_rate.store(rate, std::memory_order_release);

    const std::size_t right_channel = channels > 1 ? 1U : 0U;
    std::vector<float> interleaved;
    std::uint64_t write = 0U;
    float **planes = nullptr;

    while (!stream->cancel.load(std::memory_order_acquire)) {
        const long read = decoded->read(planes, 1024);

        if (read == 0) {
            if (stream->loop.load(std::memory_order_acquire)) {
                if (!decoded->rewind()) {
                    audio_codec::fail_music_stream(stream);
                    break;
                }

                continue;
            }

            audio_codec::end_music_stream(stream);

            break;
        }

        if (read < 0) {
            audio_codec::fail_music_stream(stream);
            break;
        }

        const auto count = static_cast<std::size_t>(read);

        const std::span<float *> rows{planes,
                                      static_cast<std::size_t>(channels)};

        const std::span<const float> left{rows.front(), count};

        const std::span<const float> right{
            rows.subspan(right_channel, 1).front(), count};

        interleaved.clear();
        audio_codec::append_interleaved_stereo(interleaved, left, right);

        write = audio_codec::write_music_frames(stream, interleaved, write);

        if (stream->cancel.load(std::memory_order_acquire)) {
            break;
        }
    }
}
} // namespace audio_detail
} // namespace manotete::engine::media
