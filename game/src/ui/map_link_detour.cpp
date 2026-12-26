#include "manotete/game/ui/map_link_detour.h"

#include <cstddef>
#include <vector>

#include "manotete/game/ui/link_detour.h"

namespace manotete::game::ui {
void map_link_detour_helpers::avoid_link_cards(
    link_route &route, const std::vector<link_card> &cards, std::size_t from,
    std::size_t to) {
    detail::link_detour::avoid_cards(route, cards, from, to);
}
} // namespace manotete::game::ui
