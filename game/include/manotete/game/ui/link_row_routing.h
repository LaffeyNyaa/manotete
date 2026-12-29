#ifndef MANO_GAME_UI_LINK_ROW_ROUTING_H
#define MANO_GAME_UI_LINK_ROW_ROUTING_H

#include <stdbool.h>
#include <stddef.h>

// Forward declarations break the cycle with map_links.h, which includes this
// header after defining the shared PODs.
typedef struct mano_link_card mano_link_card_t;
typedef struct mano_link_request mano_link_request_t;
typedef struct mano_link_route mano_link_route_t;

/// One visual row of cards, as the union-find node that merges cards sharing a
/// row and carries the merged extent once the sets settle.
typedef struct mano_link_row_state {
    int parent;
    float top;
    float bottom;
    float centre;
} mano_link_row_state_t;

/// The settled rows plus the row each card ended up on, or -1 for a card no
/// request draws.
typedef struct mano_link_row_layout {
    mano_link_row_state_t *rows;
    size_t row_count;
    int *card_rows;
    size_t card_count;
} mano_link_row_layout_t;

/// One ordered pair of rows, upper row first.
typedef struct mano_link_row_pair {
    int first;
    int second;
} mano_link_row_pair_t;

/// Per-row-pair counters and trunk levels the cross-row routes need.
typedef struct mano_link_pair_counts {
    mano_link_row_pair_t pair;
    int count;
    int vertical;
    float trunk;
} mano_link_pair_counts_t;

typedef struct mano_link_branch_counts {
    size_t upper_index;
    int lower_row;
    int count;
} mano_link_branch_counts_t;

typedef struct mano_link_pair_stats {
    mano_link_pair_counts_t *counts;
    size_t count_count;
    size_t count_capacity;
    mano_link_branch_counts_t *branches;
    size_t branch_count;
    size_t branch_capacity;
} mano_link_pair_stats_t;

/// A collection of computed routes, one per routable request in request order.
typedef struct mano_link_route_list {
    mano_link_route_t *items;
    size_t count;
    size_t capacity;
} mano_link_route_list_t;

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
                                      mano_link_pair_stats_t *stats);

/// Routes a request whose cards live on different rows.
mano_link_route_t
mano_link_row_cross_row_route(const mano_link_card_t *cards, size_t card_count,
                              const mano_link_request_t *request,
                              const mano_link_row_layout_t *layout,
                              mano_link_pair_stats_t *stats);

/// Routes every requested link, bending the ones that would cross a card.
mano_link_route_list_t
mano_link_row_route_all(const mano_link_card_t *cards, size_t card_count,
                        const mano_link_request_t *requests,
                        size_t request_count);

#include "manotete/game/ui/map_links.h"

#endif // MANO_GAME_UI_LINK_ROW_ROUTING_H
