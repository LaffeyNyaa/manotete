#include "manotete/engine/core/hash.h"

#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string_view>

namespace manotete::engine::core {
std::uint64_t fnv1a_bytes(const void *data, std::size_t size, fnv_seed seed) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    std::uint64_t hash = seed.value;

    for (const std::uint8_t unit : std::span(bytes, size)) {
        hash ^= unit;
        hash *= fnv1a_prime;
    }

    return hash;
}

std::uint64_t fnv1a(std::string_view text, std::uint64_t offset) {
    return fnv1a_bytes(text.data(), text.size(), {offset});
}
} // namespace manotete::engine::core
