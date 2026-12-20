#ifndef MANOTETE_GAME_UI_MAP_LINK_DETOUR_H
#define MANOTETE_GAME_UI_MAP_LINK_DETOUR_H

#include <cstddef>
#include <vector>

#include "manotete/game/ui/map_links.h"

namespace manotete::game::ui {
/// Bends a route around the cards it would cross, keeping every endpoint port
/// where it was; the caller decides when a same-row link may stay straight.
void avoid_link_cards(link_route &route, const std::vector<link_card> &cards,
                      std::size_t from, std::size_t to);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MAP_LINK_DETOUR_H
