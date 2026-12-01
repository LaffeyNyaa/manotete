#include "mano/engine/ui/types.h"

#include <array>
#include <cstdio>

namespace mano::engine::ui {

namespace {

constexpr std::uint8_t lerp_channel(std::uint8_t from, std::uint8_t to,
                                    float t) {
    const float value = static_cast<float>(from) +
                        (static_cast<float>(to) - static_cast<float>(from)) * t;

    if (value <= 0.0f) {
        return 0;
    }

    if (value >= 255.0f) {
        return 255;
    }

    return static_cast<std::uint8_t>(value + 0.5f);
}

constexpr std::uint64_t fnv_offset = 1469598103934665603ULL;
constexpr std::uint64_t fnv_prime = 1099511628211ULL;

std::uint64_t fnv_hash(std::string_view text, std::uint64_t seed) {
    std::uint64_t hash = seed;

    for (const char character : text) {
        hash ^=
            static_cast<std::uint64_t>(static_cast<unsigned char>(character));

        hash *= fnv_prime;
    }

    return hash;
}

} // namespace

color mix(const color &from, const color &to, float t) {
    const float amount = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);

    return {
        lerp_channel(from.r, to.r, amount), lerp_channel(from.g, to.g, amount),
        lerp_channel(from.b, to.b, amount), lerp_channel(from.a, to.a, amount)};
}

widget_id widget_key(std::string_view name) {
    return fnv_hash(name, fnv_offset);
}

widget_id widget_key(std::string_view name, std::size_t index) {
    std::array<char, 24> suffix{};

    const int length =
        std::snprintf(suffix.data(), suffix.size(), "#%zu", index);

    const std::uint64_t seed =
        length > 0
            ? fnv_hash(std::string_view(suffix.data(),
                                        static_cast<std::size_t>(length)),
                       fnv_offset)
            : fnv_offset;

    return fnv_hash(name, seed);
}

} // namespace mano::engine::ui
