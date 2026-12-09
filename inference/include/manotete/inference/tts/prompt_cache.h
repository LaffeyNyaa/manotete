#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace manotete::inference::tts {

inline constexpr std::size_t prompt_cache_slots = 8;

/** One voice and language prefix kept between utterances. */
struct prefix_slot {
    std::vector<float> rows;
    std::vector<float> keys;
    std::vector<float> values;
    std::uint64_t used = 0;
};

/** Internal data block, not a class: the key value prefixes of the speech
    backbone, evicted by least recent use. The lookup and eviction live in the
    backbone prefill unit, so this stays plain data. */
struct prompt_cache {
    std::vector<prefix_slot> slots;
    std::uint64_t clock = 0;
};

} // namespace manotete::inference::tts
