#include "manotete/game/ui/map_link_detour.h"

#include "manotete/game/ui/link_detour.h"
#include "manotete/game/ui/map_links.h"

void mano_map_link_avoid_cards(const mano_link_route_t *route,
                               const mano_link_card_t *cards, size_t card_count,
                               size_t from, size_t to) {
    if (route == NULL || cards == NULL) {
        return;
    }

    mano_link_detour_avoid_cards(route, cards, card_count, from, to);
}
