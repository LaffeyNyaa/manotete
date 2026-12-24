#include "manotete/engine/core/bytes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string_view>

namespace manotete::engine::core {
void bytes::put_u16_le(std::uint8_t *out, std::uint16_t value) {
    const std::uint32_t word = value;

    const std::array<std::uint8_t, 2> bytes = {
        static_cast<std::uint8_t>(word & 0xFFU),
        static_cast<std::uint8_t>((word >> 8U) & 0xFFU),
    };

    std::ranges::copy(bytes,
                      std::ranges::begin(std::span<std::uint8_t, 2>(out, 2)));
}

void bytes::put_u32_le(std::uint8_t *out, std::uint32_t value) {
    const std::array<std::uint8_t, 4> bytes = {
        static_cast<std::uint8_t>(value & 0xFFU),
        static_cast<std::uint8_t>((value >> 8U) & 0xFFU),
        static_cast<std::uint8_t>((value >> 16U) & 0xFFU),
        static_cast<std::uint8_t>((value >> 24U) & 0xFFU),
    };

    std::ranges::copy(bytes,
                      std::ranges::begin(std::span<std::uint8_t, 4>(out, 4)));
}

void bytes::put_u64_le(std::uint8_t *out, std::uint64_t value) {
    std::size_t index = 0;

    for (std::uint8_t &byte : std::span<std::uint8_t, 8>(out, 8)) {
        byte = static_cast<std::uint8_t>((value >> (index * 8U)) & 0xFFU);
        ++index;
    }
}

std::uint16_t get_u16_le(const std::uint8_t *in) {
    std::uint32_t value = 0;
    std::size_t index = 0;

    for (const std::uint8_t byte : std::span<const std::uint8_t, 2>(in, 2)) {
        value |= static_cast<std::uint32_t>(byte) << (index * 8U);
        ++index;
    }

    return static_cast<std::uint16_t>(value);
}

std::uint32_t get_u32_le(const std::uint8_t *in) {
    std::uint32_t value = 0;
    std::size_t index = 0;

    for (const std::uint8_t byte : std::span<const std::uint8_t, 4>(in, 4)) {
        value |= static_cast<std::uint32_t>(byte) << (index * 8U);
        ++index;
    }

    return value;
}

std::uint64_t get_u64_le(const std::uint8_t *in) {
    std::uint64_t value = 0;
    std::size_t index = 0;

    for (const std::uint8_t byte : std::span<const std::uint8_t, 8>(in, 8)) {
        value |= static_cast<std::uint64_t>(byte) << (index * 8U);
        ++index;
    }

    return value;
}

std::string_view bytes_text(const_byte_span bytes) {
    const void *raw = bytes.data();
    return {static_cast<const char *>(raw), bytes.size()};
}
} // namespace manotete::engine::core
