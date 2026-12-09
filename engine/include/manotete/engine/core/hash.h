#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace manotete::engine::core {

inline constexpr std::uint64_t fnv1a_offset = 14695981039346656037ULL;
inline constexpr std::uint64_t fnv1a_prime = 1099511628211ULL;

/** FNV-1a over a byte range; pass a previous result as `offset` to chain a
    hash over several buffers. Kept apart from `fnv1a` so a `const char *` and a
    running hash can never bind as pointer and size by mistake. */
inline std::uint64_t fnv1a_bytes(const void *data, std::size_t size,
                                 std::uint64_t offset = fnv1a_offset) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    std::uint64_t hash = offset;

    for (std::size_t index = 0; index < size; ++index) {
        hash ^= bytes[index];
        hash *= fnv1a_prime;
    }

    return hash;
}

inline std::uint64_t fnv1a(std::string_view text,
                           std::uint64_t offset = fnv1a_offset) {
    return fnv1a_bytes(text.data(), text.size(), offset);
}

} // namespace manotete::engine::core
