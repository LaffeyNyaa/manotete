#include "manotete/game/net/roles.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/net/protocol.h"

namespace manotete::game::net {

message_claim claim_of(const playable_role &role) {
    message_claim claim{};

    wire_copy(claim.character_id, sizeof(claim.character_id), role.id);
    wire_copy(claim.character_name, sizeof(claim.character_name), role.name);

    claim.color[0] = role.color[0];
    claim.color[1] = role.color[1];
    claim.color[2] = role.color[2];

    return claim;
}

bool claim_empty(const message_claim &claim) {
    return wire_text(claim.character_id, sizeof(claim.character_id)).empty();
}

} // namespace manotete::game::net
