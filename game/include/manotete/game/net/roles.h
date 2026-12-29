#ifndef MANO_GAME_NET_ROLES_H
#define MANO_GAME_NET_ROLES_H

#include <stdbool.h>

#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/roles_types.h"

/// Packs one playable role into the claim sent with `MANO_MSG_ENTER`.
/// @param role Borrowed role; must not be NULL.
/// @return The packed claim, zeroed on failure.
mano_message_claim_t mano_roles_claim_of(const mano_playable_role_t *role);

/// @return True when a claim carries no character to bind.
bool mano_roles_claim_empty(const mano_message_claim_t *claim);

#endif // MANO_GAME_NET_ROLES_H
