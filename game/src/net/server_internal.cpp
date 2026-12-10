#include "manotete/game/net/server_internal.h"

#include <cstdint>

#include "manotete/game/net/server.h"

namespace manotete::game::net {

join_admission admit_member(bool already_joined, std::uint32_t members,
                            std::uint32_t capacity) {
    if (already_joined) {
        return join_admission::AlreadyMember;
    }

    return members < capacity ? join_admission::Joined : join_admission::Full;
}

} // namespace manotete::game::net
