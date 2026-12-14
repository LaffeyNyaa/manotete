#ifndef MANOTETE_GAME_NET_ROLES_H
#define MANOTETE_GAME_NET_ROLES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/net/protocol.h"

namespace manotete::game::net {
/** A character the local player may claim after connecting. `preview` is an
    absolute path so the interface can load it directly; `has_local` says
    whether this machine owns the character files and can provide them. */
struct playable_role {
    std::string id;
    std::string name;
    std::array<std::uint8_t, 3> color{};
    std::string preview;
    std::array<std::uint8_t, hash_size> preview_hash{};
    std::size_t local_index = 0;
    std::uint32_t resource_owner = 0;
    bool has_local = false;
    bool has_preview_hash = false;
    bool unique = false;
    bool taken = false;
};

message_claim claim_of(const playable_role &role);

/** True when a claim carries no character to bind. */
bool claim_empty(const message_claim &claim);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_ROLES_H
