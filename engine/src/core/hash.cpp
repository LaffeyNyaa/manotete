#include "manotete/engine/core/hash.h"

#include <cstddef>

namespace manotete::engine::core {

std::uint64_t fnv1a_bytes(const void *data, std::size_t size,
                          std::uint64_t offset) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    std::uint64_t hash = offset;

    for (std::size_t index = 0; index < size; ++index) {
        hash ^= bytes[index];
        hash *= fnv1a_prime;
    }

    return hash;
}

std::uint64_t fnv1a(std::string_view text, std::uint64_t offset) {
    return fnv1a_bytes(text.data(), text.size(), offset);
}

} // namespace manotete::engine::core
