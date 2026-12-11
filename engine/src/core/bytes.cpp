#include "manotete/engine/core/bytes.h"

#include <cstddef>

namespace manotete::engine::core {
void put_u16_le(std::uint8_t *out, std::uint16_t value) {
    const std::uint32_t word = value;

    out[0] = static_cast<std::uint8_t>(word & 0xFFu);
    out[1] = static_cast<std::uint8_t>((word >> 8u) & 0xFFu);
}

void put_u32_le(std::uint8_t *out, std::uint32_t value) {
    out[0] = static_cast<std::uint8_t>(value & 0xFFu);
    out[1] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
    out[2] = static_cast<std::uint8_t>((value >> 16u) & 0xFFu);
    out[3] = static_cast<std::uint8_t>((value >> 24u) & 0xFFu);
}

void put_u64_le(std::uint8_t *out, std::uint64_t value) {
    for (std::size_t index = 0; index < 8; ++index) {
        out[index] = static_cast<std::uint8_t>((value >> (index * 8u)) & 0xFFu);
    }
}

std::uint16_t get_u16_le(const std::uint8_t *in) {
    const std::uint32_t low = in[0];
    const std::uint32_t high = in[1];

    return static_cast<std::uint16_t>(low | (high << 8u));
}

std::uint32_t get_u32_le(const std::uint8_t *in) {
    return static_cast<std::uint32_t>(in[0]) |
           static_cast<std::uint32_t>(in[1]) << 8u |
           static_cast<std::uint32_t>(in[2]) << 16u |
           static_cast<std::uint32_t>(in[3]) << 24u;
}

std::uint64_t get_u64_le(const std::uint8_t *in) {
    std::uint64_t value = 0;

    for (std::size_t index = 0; index < 8; ++index) {
        value |= static_cast<std::uint64_t>(in[index]) << (index * 8u);
    }

    return value;
}
} // namespace manotete::engine::core
