#include "manotete/game/net/lobby.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/net/net_collections.h"

void mano_playable_role_destroy(mano_playable_role_t *role) {
    if (role == NULL) {
        return;
    }

    free(role->id);
    free(role->name);
    free(role->preview);
    memset(role, 0, sizeof(*role));
}

void mano_playable_role_list_destroy(mano_playable_role_list_t *list) {
    if (list == NULL || list->items == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        mano_playable_role_destroy(&list->items[index]);
    }

    MANO_NET_LIST_DESTROY(list);
}

mano_playable_role_list_t mano_playable_roles(const void *game) {
    mano_playable_role_list_t roles = {0};

    if (game == NULL) {
        return roles;
    }

    const mano_character_t *character =
        mano_game_current_character((mano_game_t *)game);

    if (character == NULL || character->id == NULL) {
        return roles;
    }

    mano_playable_role_t role;
    memset(&role, 0, sizeof(role));
    role.id = mano_net_str_dup(character->id, strlen(character->id));

    role.name = mano_net_str_dup(
        character->name != NULL ? character->name : character->id,
        strlen(character->name != NULL ? character->name : character->id));

    memcpy(role.color, character->color, sizeof(role.color));
    role.has_local = true;
    MANO_NET_LIST_PUSH(&roles, role);
    return roles;
}
