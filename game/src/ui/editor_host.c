#include "manotete/game/ui/editor_host.h"

#include <stdlib.h>

struct mano_editor_host {
    mano_game_t *owner;
};

mano_editor_host_t *mano_editor_host_create(mano_game_t *owner) {
    mano_editor_host_t *host = calloc(1, sizeof(*host));

    if (host != NULL) {
        host->owner = owner;
    }

    return host;
}

void mano_editor_host_destroy(mano_editor_host_t *host) { free(host); }

mano_game_t *mano_editor_host_owner(const mano_editor_host_t *host) {
    return host != NULL ? host->owner : NULL;
}
