#ifndef MANO_GAME_UI_LINK_DETOUR_H
#define MANO_GAME_UI_LINK_DETOUR_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/map_links.h"

/// Appends an anchor, folding it into the previous leg when it continues the
/// same straight run so two collinear segments never stay on the route.
void mano_link_detour_append_anchor(const mano_link_route_t *route,
                                    mano_link_anchor_t point);

/// Appends a detour path; the shared first anchor is already on the route.
void mano_link_detour_append_detour(mano_link_route_t *route,
                                    const mano_link_anchor_t *path,
                                    size_t count);

/// Applies the early hop and moves the shared endpoint onto its side lane.
/// @return True when a clear hop was found.
bool mano_link_detour_apply_hop(
    const mano_link_route_t *route, mano_link_anchor_t *original,
    size_t original_count, size_t i, mano_link_anchor_t start,
    mano_link_anchor_t end, float shift, const mano_link_card_t *hit,
    size_t hit_count, const mano_link_card_t *obstacles, size_t obstacle_count);

/// Whether the bend shared with the next segment could be routed around.
/// @return True when a clear corner route was found.
bool mano_link_detour_corner_route(
    const mano_link_route_t *route, const mano_link_anchor_t *original,
    size_t original_count, size_t i, mano_link_anchor_t start,
    mano_link_anchor_t end, const mano_link_card_t *hit, size_t hit_count,
    const mano_link_card_t *obstacles, size_t obstacle_count);

/// Detours only around cards actually hit, without changing the route ports.
void mano_link_detour_avoid_cards(mano_link_route_t *route,
                                  const mano_link_card_t *cards,
                                  size_t card_count, size_t from, size_t to);

#endif // MANO_GAME_UI_LINK_DETOUR_H
