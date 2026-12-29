#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/new_game_view.h"

void mano_lobby_host_draw_new(const mano_lobby_host_t *host) {
    mano_new_game_view_draw(mano_lobby_host_owner(host));
}
