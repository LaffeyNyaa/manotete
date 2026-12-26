#include <vector>

#include "manotete/game/ui/map_links.h"

#include "link_row_routing.h"

namespace manotete::game::ui {
link_route route_link(const link_card &from, const link_card &to, bool faint) {
    return detail::link_row_routing::direct_route(from, to, faint);
}

std::vector<link_route> route_links(const std::vector<link_card> &cards,
                                    const std::vector<link_request> &requests) {
    return detail::link_row_routing::route_all(cards, requests);
}
} // namespace manotete::game::ui
