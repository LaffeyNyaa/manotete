#include "manotete/inference/gpu/cache.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "manotete/inference/gpu/backend.h"

namespace manotete::inference::gpu {
std::uint64_t hash(const hash_input &input) {
    std::uint64_t value = input.seed;

    const std::span<const unsigned char> bytes{
        static_cast<const unsigned char *>(input.data), input.size};

    for (const unsigned char unit : bytes) {
        value ^= unit;
        value *= 0x100000001b3ULL;
    }

    return value;
}

namespace {
std::string cache_concat(std::string_view first, std::string_view second) {
    const bool separator = !first.empty() && first.back() != '/' &&
                           first.back() != '\\' && !second.empty() &&
                           second.front() != '/';

    std::string joined;
    joined.reserve(first.size() + second.size() + (separator ? 1U : 0U));
    joined += first;

    if (separator) {
        joined += '/';
    }

    joined += second;
    return joined;
}
} // namespace

std::string cache_join(std::string_view directory, std::string_view name) {
    return cache_concat(directory, name);
}
} // namespace manotete::inference::gpu
