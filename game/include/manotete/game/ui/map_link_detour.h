#ifndef MANO_GAME_UI_MAP_LINK_DETOUR_H
#define MANO_GAME_UI_MAP_LINK_DETOUR_H

#include <stddef.h>

#include "manotete/game/ui/map_links.h"

/// Detours `route` around cards it would cross, delegating to the shared link
/// detour router.
void mano_map_link_avoid_cards(const mano_link_route_t *route,
                               const mano_link_card_t *cards, size_t card_count,
                               size_t from, size_t to);

#endif // MANO_GAME_UI_MAP_LINK_DETOUR_H
