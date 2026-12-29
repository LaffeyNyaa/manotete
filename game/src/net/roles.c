#include "manotete/game/net/roles.h"

#include <string.h>

#include "manotete/game/net/net_util.h"
#include "manotete/game/net/wire_writer.h"

mano_message_claim_t mano_roles_claim_of(const mano_playable_role_t *role) {
    mano_message_claim_t claim;
    memset(&claim, 0, sizeof(claim));

    if (role == NULL) {
        return claim;
    }

    mano_net_field_copy(claim.character_id, sizeof(claim.character_id),
                        role->id, role->id != NULL ? strlen(role->id) : 0U);

    mano_net_field_copy(claim.character_name, sizeof(claim.character_name),
                        role->name,
                        role->name != NULL ? strlen(role->name) : 0U);

    memcpy(claim.color, role->color, sizeof(claim.color));
    return claim;
}

bool mano_roles_claim_empty(const mano_message_claim_t *claim) {
    if (claim == NULL) {
        return true;
    }

    size_t size = 0U;
    mano_wire_text(claim->character_id, sizeof(claim->character_id), &size);
    return size == 0U;
}
