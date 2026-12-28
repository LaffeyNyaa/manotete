#include "manotete/game/net/roles.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/wire_writer.h"

namespace manotete::game::net {
message_claim claim_of(const playable_role &role) {
    message_claim claim{};

    wire_writer{claim.character_id}.copy(role.id);
    wire_writer{claim.character_name}.copy(role.name);

    claim.color.at(0) = role.color.at(0);
    claim.color.at(1) = role.color.at(1);
    claim.color.at(2) = role.color.at(2);

    return claim;
}

bool claim_empty(const message_claim &claim) {
    return wire_text(claim.character_id).empty();
}
} // namespace manotete::game::net
