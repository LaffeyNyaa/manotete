#include "manotete/game/video/pcm_block_reader.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <memory>
#include <vector>

#include "manotete/game/core/byte_cast.h"

namespace manotete::game::video {
struct pcm_block_reader::impl {
    std::istream *pcm;

    std::size_t read(std::vector<std::int16_t> &buffer,
                     std::size_t frames) const {
        const std::size_t wanted =
            std::min(frames * 2U, buffer.size()) * sizeof(std::int16_t);

        std::size_t count = 0;

        if (*pcm) {
            pcm->read(core::byte_cast::as_chars(buffer.data()),
                      static_cast<std::streamsize>(wanted));

            count =
                static_cast<std::size_t>(pcm->gcount()) / sizeof(std::int16_t);
        }

        std::fill(buffer.begin() + static_cast<std::ptrdiff_t>(count),
                  buffer.end(), std::int16_t{0});

        return count;
    }
};

pcm_block_reader::pcm_block_reader(std::istream &pcm)
    : impl_(std::make_unique<impl>(impl{.pcm = &pcm})) {}

pcm_block_reader::~pcm_block_reader() = default;

std::size_t pcm_block_reader::read(std::vector<std::int16_t> &buffer,
                                   std::size_t frames) {
    return impl_->read(buffer, frames);
}
} // namespace manotete::game::video
