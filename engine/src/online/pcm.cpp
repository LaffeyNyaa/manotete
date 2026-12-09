#include "manotete/engine/online/pcm.h"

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
        const std::uint8_t pair[] = {state.pending,
                                     static_cast<std::uint8_t>(bytes.front())};

        samples.push_back(std::bit_cast<std::int16_t>(core::get_u16_le(pair)));
        state.has_pending = false;
        offset = 1;
    }

    while (offset + 1 < bytes.size()) {
        samples.push_back(std::bit_cast<std::int16_t>(core::get_u16_le(
            reinterpret_cast<const std::uint8_t *>(bytes.data() + offset))));

        offset += 2;
    }

    if (offset < bytes.size()) {
        state.pending = static_cast<std::uint8_t>(bytes[offset]);
        state.has_pending = true;
    }

    return samples;
}

} // namespace manotete::engine::online
