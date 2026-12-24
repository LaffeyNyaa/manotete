#ifndef MANOTETE_ENGINE_CORE_HASH_H
#define MANOTETE_ENGINE_CORE_HASH_H

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace manotete::engine::core {
inline constexpr std::uint64_t fnv1a_offset = 14695981039346656037ULL;
inline constexpr std::uint64_t fnv1a_prime = 1099511628211ULL;

/// A running FNV-1a value threaded through several buffers. Bundled into a
/// struct so a byte count and a running hash, both 64-bit, can never land in
/// each other's slot at a call site.
struct fnv_seed {
    std::uint64_t value = fnv1a_offset;
};

/// Kept apart from `fnv1a` because a raw byte range is not text: a pointer and
/// a count must never bind to the view's seed slot.
/// @param seed Previous running state for chaining several buffers.
/// @return Running 64-bit FNV-1a hash.
std::uint64_t fnv1a_bytes(const void *data, std::size_t size,
                          fnv_seed seed = {});

std::uint64_t fnv1a(std::string_view text, std::uint64_t offset = fnv1a_offset);
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_HASH_H
