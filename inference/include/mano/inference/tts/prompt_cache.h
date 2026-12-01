#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mano::inference::tts {

inline constexpr std::size_t prompt_cache_slots = 8;

/** One voice and language prefix kept between utterances. */
struct prefix_slot {
    std::vector<float> rows;
    std::vector<float> keys;
    std::vector<float> values;
    std::uint64_t used = 0;
};

/** Key value prefixes of the speech backbone, evicted by least recent use. */
struct prompt_cache {
    std::vector<prefix_slot> slots;
    std::uint64_t clock = 0;
};

} // namespace mano::inference::tts
