#ifndef MANO_GAME_UI_LINK_ROW_ROUTING_TYPES_H
#define MANO_GAME_UI_LINK_ROW_ROUTING_TYPES_H

#include <stdbool.h>
#include <stddef.h>

// Forward declarations keep this header free of map_links.h.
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

#endif // MANO_GAME_UI_LINK_ROW_ROUTING_TYPES_H
