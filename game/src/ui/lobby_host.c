#include "manotete/game/ui/lobby_host.h"

#include <stdlib.h>

#include "manotete/game/core/game.h"

struct mano_lobby_host {
    mano_game_t *owner;
};

mano_lobby_host_t *mano_lobby_host_create(mano_game_t *owner) {
    mano_lobby_host_t *host = malloc(sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->owner = owner;
    return host;
}

void mano_lobby_host_destroy(mano_lobby_host_t *host) { free(host); }

mano_game_t *mano_lobby_host_owner(const mano_lobby_host_t *host) {
    return host->owner;
}
