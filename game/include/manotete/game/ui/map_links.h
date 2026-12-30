#ifndef MANO_GAME_UI_MAP_LINKS_H
#define MANO_GAME_UI_MAP_LINKS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/link_row_routing.h"
#include "manotete/game/ui/map_links_types.h"

typedef struct mano_map mano_map_t;

/// Releases `route`'s owned points.
void mano_link_route_destroy(mano_link_route_t *route);

/// Releases `list`'s owned requests.
void mano_link_request_list_destroy(mano_link_request_list_t *list);

/// Releases `list`'s owned segments.
void mano_link_segment_list_destroy(mano_link_segment_list_t *list);

/// Whether two heights belong to the same storey.
bool mano_map_same_floor(float a, float b);

/// Collects each adjacency on the open storey once, faint when off-storey.
bool mano_map_link_requests(const mano_map_t *map_data, float floor_y,
                            const mano_link_card_t *cards, size_t card_count,
                            mano_link_request_list_t *out);

/// Routes one adjacency directly, from the nearest facing edges.
mano_link_route_t mano_map_route_link(const mano_link_card_t *from,
                                      const mano_link_card_t *to, bool faint);

/// Routes requests on orthogonal paths with an independent trunk per row pair.
mano_link_route_list_t mano_map_route_links(const mano_link_card_t *cards,
                                            size_t card_count,
                                            const mano_link_request_t *requests,
                                            size_t request_count);

/// Rasterises routes into non-overlapping, merged two-dp rectangles.
mano_link_segment_list_t
mano_map_build_segments(const mano_link_route_t *routes, size_t route_count);

#endif // MANO_GAME_UI_MAP_LINKS_H
