#ifndef MANOTETE_GAME_NET_BOT_BRAIN_INTERNAL_TYPES_H
#define MANOTETE_GAME_NET_BOT_BRAIN_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::game::net {
/// Where a closer scan runs: the first byte it may read and the byte one past
/// the last a closer may belong to.
struct closer_bounds {
    std::size_t from;
    std::size_t until;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_BOT_BRAIN_INTERNAL_TYPES_H
