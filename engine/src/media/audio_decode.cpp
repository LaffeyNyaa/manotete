#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/wav_decoder.h"
#include "manotete/engine/platform/file.h"

namespace manotete::engine::media {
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
            detail::wav_decoder::decode(data.data(), data.size(), &rate);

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
                detail::wav_decoder::decode(data.data(), data.size(), &rate);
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
