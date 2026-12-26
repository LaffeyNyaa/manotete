#ifndef MANOTETE_GAME_NET_SERVER_HANDLERS_INTERNAL_TYPES_H
#define MANOTETE_GAME_NET_SERVER_HANDLERS_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::game::net {
/// An older hello ends after the protocol number, so a short packet is read
/// only as far as the version and never as the newer layout.
struct legacy_hello_version {
    std::uint32_t version;
};

static_assert(sizeof(legacy_hello_version) == 4);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_HANDLERS_INTERNAL_TYPES_H
