#include "manotete/engine/online/pcm.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "manotete/engine/core/bytes.h"

namespace manotete::engine::online {
std::vector<std::int16_t> pcm16_feed(pcm16_state &state,
                                     std::string_view bytes) {
    std::vector<std::int16_t> samples;
    samples.reserve((bytes.size() + (state.has_pending ? 1U : 0U)) / 2);
    std::size_t offset = 0;

    if (state.has_pending && !bytes.empty()) {
        const std::array<std::uint8_t, 2> pair = {
            state.pending,
            static_cast<std::uint8_t>(bytes.front()),
        };

        samples.push_back(
            std::bit_cast<std::int16_t>(core::get_u16_le(pair.data())));

        state.has_pending = false;
        offset = 1;
    }

    std::string_view rest = bytes.substr(offset);

    while (rest.size() >= 2) {
        const std::array pair = {
            static_cast<std::uint8_t>(rest.front()),
            static_cast<std::uint8_t>(rest.at(1)),
        };

        samples.push_back(
            std::bit_cast<std::int16_t>(core::get_u16_le(pair.data())));

        rest = rest.substr(2);
    }

    if (!rest.empty()) {
        state.pending = static_cast<std::uint8_t>(rest.front());
        state.has_pending = true;
    }

    return samples;
}
} // namespace manotete::engine::online
