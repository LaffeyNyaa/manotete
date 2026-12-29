#include "manotete/game/ui/map_link_routing.h"

#include "manotete/game/ui/link_row_routing.h"

mano_link_route_t mano_map_route_link(const mano_link_card_t *from,
                                      const mano_link_card_t *to, bool faint) {
    if (from == NULL || to == NULL) {
        return (mano_link_route_t){0};
    }

    return mano_link_row_direct_route(from, to, faint);
}

mano_link_route_list_t mano_map_route_links(const mano_link_card_t *cards,
                                            size_t card_count,
                                            const mano_link_request_t *requests,
                                            size_t request_count) {
    return mano_link_row_route_all(cards, card_count, requests, request_count);
}
