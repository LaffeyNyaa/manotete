#ifndef MANO_GAME_UI_LINK_ROW_ROUTING_H
#define MANO_GAME_UI_LINK_ROW_ROUTING_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/link_row_routing_types.h"
#include "manotete/game/ui/map_links.h"

// Forward declarations break the cycle with map_links.h, which includes this
// header after defining the shared PODs.
typedef struct mano_link_card mano_link_card_t;

typedef struct mano_link_request mano_link_request_t;

typedef struct mano_link_route mano_link_route_t;

/// Releases every route and the item block of `list`.
void mano_link_route_list_destroy(mano_link_route_list_t *list);

/// Releases `layout`'s owned arrays.
void mano_link_row_layout_destroy(mano_link_row_layout_t *layout);

/// Releases `stats`'s owned arrays.
void mano_link_pair_stats_destroy(mano_link_pair_stats_t *stats);

/// @return The root of the set `index` belongs to, path-compressed.
int mano_link_row_find_row(mano_link_row_state_t *rows, size_t row_count,
                           int index);

/// Merges the cards that share a visual row so a link between two cards of one
/// row leaves straight instead of bending around them.
mano_link_row_layout_t mano_link_row_build_rows(const mano_link_card_t *cards,
                                                size_t card_count,
                                                const bool *participating);

/// A straight run between two cards of the same row.
mano_link_route_t mano_link_row_direct_route(const mano_link_card_t *from,
                                             const mano_link_card_t *to,
                                             bool faint);

/// Counts the requests between each pair of rows and fixes where each pair's
/// trunk runs, so the cross-row routes share one level.
void mano_link_row_collect_pair_stats(const mano_link_card_t *cards,
                                      size_t card_count,
                                      const mano_link_request_t *requests,
                                      size_t request_count,
                                      const mano_link_row_layout_t *layout,
                                      const mano_link_pair_stats_t *stats);

/// Routes a request whose cards live on different rows.
mano_link_route_t
mano_link_row_cross_row_route(const mano_link_card_t *cards, size_t card_count,
                              const mano_link_request_t *request,
                              const mano_link_row_layout_t *layout,
                              const mano_link_pair_stats_t *stats);

/// Routes every requested link, bending the ones that would cross a card.
mano_link_route_list_t
mano_link_row_route_all(const mano_link_card_t *cards, size_t card_count,
                        const mano_link_request_t *requests,
                        size_t request_count);

#endif // MANO_GAME_UI_LINK_ROW_ROUTING_H
