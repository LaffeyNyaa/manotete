#include "manotete/engine/media/mp3_decoder.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#define DR_MP3_NO_STDIO
#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/platform/file.h"

namespace manotete::engine::media::detail {
void mp3_decoder::drmp3_closer::operator()(drmp3 *decoder) const {
    drmp3_uninit(decoder);
}

decoded_mp3 mp3_decoder::decode_frames(const std::string &path) {
    const std::vector<std::uint8_t> data = platform::file::file_io::read(path);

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
} // namespace manotete::engine::media::detail
