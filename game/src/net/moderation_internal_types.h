#ifndef MANOTETE_GAME_NET_MODERATION_INTERNAL_TYPES_H
#define MANOTETE_GAME_NET_MODERATION_INTERNAL_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace manotete::game::net {
/// One folded code point and the index just past the bytes it was decoded from,
/// so a scan advances without holding a mutable index across calls.
struct folded_unit {
    std::uint32_t code = 0;
    std::size_t next = 0;
};

/// The prohibited and advertisement terms bucketed by their leading byte, so a
/// scan only compares the terms whose first character it actually contains.
struct word_buckets {
    std::array<std::vector<std::string_view>, 256> prohibited;
    std::array<std::vector<std::string_view>, 256> advertisement;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_MODERATION_INTERNAL_TYPES_H
