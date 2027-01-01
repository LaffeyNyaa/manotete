#include "manotete/game/ui/link_row_routing.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/ui/link_detour.h"

static float mano_link_centre_y(const mano_link_card_t *card) {
    return card->y + (card->height * 0.5F);
}

static float mano_link_centre_x(const mano_link_card_t *card) {
    return card->x + (card->width * 0.5F);
}

static float mano_link_bottom(const mano_link_card_t *card) {
    return card->y + card->height;
}

static float mano_link_vertical_gap(const mano_link_card_t *a,
                                    const mano_link_card_t *b) {
    return fabsf(mano_link_centre_y(a) - mano_link_centre_y(b)) -
           ((a->height + b->height) * 0.5F);
}

static bool mano_link_same_row_link(const mano_link_card_t *from,
                                    const mano_link_card_t *to) {
    return mano_link_vertical_gap(from, to) < 0.0F;
}

static mano_link_anchor_t mano_link_centre_anchor(const mano_link_card_t *card,
                                                  float y) {
    return (mano_link_anchor_t){.x = mano_link_centre_x(card), .y = y};
}

static void mano_link_route_push(mano_link_route_t *route,
                                 mano_link_anchor_t point) {
    if (route->point_count == route->point_capacity) {
        const size_t next =
            route->point_capacity > 0 ? route->point_capacity * 2U : 8U;

        mano_link_anchor_t *grown =
            realloc(route->points, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        route->points = grown;
        route->point_capacity = next;
    }

    route->points[route->point_count++] = point;
}

static mano_link_route_t mano_link_route_make(const mano_link_anchor_t *points,
                                              size_t count, bool faint) {
    mano_link_route_t route = {0};
    route.faint = faint;
    mano_link_route_push(&route, points[0]);

    for (size_t i = 1; i < count; ++i) {
        mano_link_route_push(&route, points[i]);
    }

    return route;
}

static void mano_link_route_reverse(mano_link_route_t *route) {
    for (size_t i = 0; i < route->point_count / 2U; ++i) {
        const mano_link_anchor_t tmp = route->points[i];
        route->points[i] = route->points[route->point_count - 1U - i];
        route->points[route->point_count - 1U - i] = tmp;
    }
}

void mano_link_route_list_destroy(mano_link_route_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i].points);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void mano_link_row_layout_destroy(mano_link_row_layout_t *layout) {
    if (layout == NULL) {
        return;
    }

    free(layout->rows);
    free(layout->card_rows);
    layout->rows = NULL;
    layout->card_rows = NULL;
    layout->row_count = 0;
    layout->card_count = 0;
}

void mano_link_pair_stats_destroy(mano_link_pair_stats_t *stats) {
    if (stats == NULL) {
        return;
    }

    free(stats->counts);
    free(stats->branches);
    stats->counts = NULL;
    stats->branches = NULL;
    stats->count_count = 0;
    stats->branch_count = 0;
}

int mano_link_row_find_row(mano_link_row_state_t *rows, size_t row_count,
                           int index) {
    if (rows == NULL || index < 0 || (size_t)index >= row_count) {
        return -1;
    }

    int root = index;

    while (rows[root].parent != root) {
        root = rows[root].parent;
    }

    while (rows[index].parent != root) {
        const int next = rows[index].parent;
        rows[index].parent = root;
        index = next;
    }

    return root;
}

mano_link_row_layout_t mano_link_row_build_rows(const mano_link_card_t *cards,
                                                size_t card_count,
                                                const bool *participating) {
    mano_link_row_layout_t layout = {0};
    layout.card_count = card_count;
    layout.card_rows = malloc(card_count * sizeof(*layout.card_rows));

    if (layout.card_rows == NULL) {
        return layout;
    }

    for (size_t i = 0; i < card_count; ++i) {
        layout.card_rows[i] = -1;
    }

    int *indices = malloc(card_count * sizeof(*indices));

    if (indices == NULL) {
        mano_link_row_layout_destroy(&layout);
        return layout;
    }

    size_t index_count = 0;

    for (size_t i = 0; i < card_count; ++i) {
        if (participating != NULL && participating[i]) {
            indices[index_count++] = (int)i;
        }
    }

    layout.row_count = index_count;

    layout.rows =
        calloc(index_count > 0 ? index_count : 1U, sizeof(*layout.rows));

    if (layout.rows == NULL) {
        free(indices);
        mano_link_row_layout_destroy(&layout);
        return layout;
    }

    for (size_t i = 0; i < index_count; ++i) {
        const mano_link_card_t *card = &cards[indices[i]];
        layout.rows[i].parent = (int)i;
        layout.rows[i].top = card->y;
        layout.rows[i].bottom = mano_link_bottom(card);
        layout.rows[i].centre = mano_link_centre_y(card);
        layout.card_rows[indices[i]] = (int)i;
    }

    for (size_t i = 0; i < index_count; ++i) {
        for (size_t j = i + 1U; j < index_count; ++j) {
            if (mano_link_vertical_gap(&cards[indices[i]], &cards[indices[j]]) <
                0.0F) {
                const int root_j =
                    mano_link_row_find_row(layout.rows, index_count, (int)j);

                const int root_i =
                    mano_link_row_find_row(layout.rows, index_count, (int)i);

                if (root_j >= 0 && root_i >= 0) {
                    layout.rows[root_j].parent = root_i;
                }
            }
        }
    }

    int *counts = calloc(index_count > 0 ? index_count : 1U, sizeof(*counts));
    float *tops = calloc(index_count > 0 ? index_count : 1U, sizeof(*tops));

    float *bottoms =
        calloc(index_count > 0 ? index_count : 1U, sizeof(*bottoms));

    float *centres =
        calloc(index_count > 0 ? index_count : 1U, sizeof(*centres));

    if (counts == NULL || tops == NULL || bottoms == NULL || centres == NULL) {
        free(counts);
        free(tops);
        free(bottoms);
        free(centres);
        free(indices);
        mano_link_row_layout_destroy(&layout);
        return layout;
    }

    for (size_t i = 0; i < index_count; ++i) {
        const mano_link_card_t *card = &cards[indices[i]];

        const int root =
            mano_link_row_find_row(layout.rows, index_count, (int)i);

        layout.card_rows[indices[i]] = root;

        if (root < 0) {
            continue;
        }

        if (counts[root] == 0) {
            tops[root] = card->y;
            bottoms[root] = mano_link_bottom(card);
        } else {
            tops[root] = tops[root] < card->y ? tops[root] : card->y;
            const float bottom = mano_link_bottom(card);
            bottoms[root] = bottoms[root] > bottom ? bottoms[root] : bottom;
        }

        centres[root] += mano_link_centre_y(card);
        ++counts[root];
    }

    for (size_t i = 0; i < index_count; ++i) {
        if (counts[i] > 0) {
            layout.rows[i].top = tops[i];
            layout.rows[i].bottom = bottoms[i];
            layout.rows[i].centre = centres[i] / (float)counts[i];
        }
    }

    free(counts);
    free(tops);
    free(bottoms);
    free(centres);
    free(indices);
    return layout;
}

mano_link_route_t mano_link_row_direct_route(const mano_link_card_t *from,
                                             const mano_link_card_t *to,
                                             bool faint) {
    if (mano_link_vertical_gap(from, to) >= 0.0F) {
        const bool downwards =
            mano_link_centre_y(to) >= mano_link_centre_y(from);

        const mano_link_anchor_t start = mano_link_centre_anchor(
            from, downwards ? mano_link_bottom(from) : from->y);

        const mano_link_anchor_t end = mano_link_centre_anchor(
            to, downwards ? to->y : mano_link_bottom(to));

        const float trunk = (start.y + end.y) * 0.5F;

        const mano_link_anchor_t points[4] = {
            start,
            {.x = start.x, .y = trunk},
            {.x = end.x, .y = trunk},
            end,
        };

        return mano_link_route_make(points, 4U, faint);
    }

    const bool rightwards = mano_link_centre_x(to) >= mano_link_centre_x(from);

    const mano_link_anchor_t start = {
        .x = rightwards ? from->x + from->width : from->x,
        .y = mano_link_centre_y(from),
    };

    const mano_link_anchor_t end = {
        .x = rightwards ? to->x : to->x + to->width,
        .y = mano_link_centre_y(to),
    };

    if (start.y == end.y) {
        const mano_link_anchor_t points[2] = {start, end};
        return mano_link_route_make(points, 2U, faint);
    }

    const float middle_x = (start.x + end.x) * 0.5F;

    const mano_link_anchor_t points[4] = {
        start,
        {.x = middle_x, .y = start.y},
        {.x = middle_x, .y = end.y},
        end,
    };

    return mano_link_route_make(points, 4U, faint);
}

static mano_link_row_pair_t
mano_link_oriented_pair(const mano_link_row_layout_t *layout, int first,
                        int second) {
    return layout->rows[first].centre <= layout->rows[second].centre
               ? (mano_link_row_pair_t){.first = first, .second = second}

               : (mano_link_row_pair_t){.first = second, .second = first};
}

static bool mano_link_pair_equal(mano_link_row_pair_t a,
                                 mano_link_row_pair_t b) {
    return a.first == b.first && a.second == b.second;
}

static mano_link_pair_counts_t *
mano_link_pair_slot(mano_link_pair_stats_t *stats, mano_link_row_pair_t pair,
                    bool create) {
    for (size_t i = 0; i < stats->count_count; ++i) {
        if (mano_link_pair_equal(stats->counts[i].pair, pair)) {
            return &stats->counts[i];
        }
    }

    if (!create) {
        return NULL;
    }

    if (stats->count_count == stats->count_capacity) {
        const size_t next =
            stats->count_capacity > 0 ? stats->count_capacity * 2U : 8U;

        mano_link_pair_counts_t *grown =
            realloc(stats->counts, next * sizeof(*grown));

        if (grown == NULL) {
            return NULL;
        }

        stats->counts = grown;
        stats->count_capacity = next;
    }

    mano_link_pair_counts_t *slot = &stats->counts[stats->count_count++];
    memset(slot, 0, sizeof(*slot));
    slot->pair = pair;
    return slot;
}

static void mano_link_branch_bump(mano_link_pair_stats_t *stats,
                                  size_t upper_index, int lower_row) {
    for (size_t i = 0; i < stats->branch_count; ++i) {
        if (stats->branches[i].upper_index == upper_index &&
            stats->branches[i].lower_row == lower_row) {
            ++stats->branches[i].count;
            return;
        }
    }

    if (stats->branch_count == stats->branch_capacity) {
        const size_t next =
            stats->branch_capacity > 0 ? stats->branch_capacity * 2U : 12U;

        mano_link_branch_counts_t *grown =
            realloc(stats->branches, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        stats->branches = grown;
        stats->branch_capacity = next;
    }

    mano_link_branch_counts_t *slot = &stats->branches[stats->branch_count++];
    slot->upper_index = upper_index;
    slot->lower_row = lower_row;
    slot->count = 1;
}

void mano_link_row_collect_pair_stats(const mano_link_card_t *cards,
                                      size_t card_count,
                                      const mano_link_request_t *requests,
                                      size_t request_count,
                                      const mano_link_row_layout_t *layout,
                                      const mano_link_pair_stats_t *stats) {
    if (layout == NULL || stats == NULL) {
        return;
    }

    for (size_t i = 0; i < request_count; ++i) {
        const mano_link_request_t *request = &requests[i];

        if (request->from >= card_count || request->to >= card_count ||
            layout->card_rows[request->from] < 0 ||
            layout->card_rows[request->to] < 0) {
            continue;
        }

        const int from_row = layout->card_rows[request->from];
        const int to_row = layout->card_rows[request->to];

        if (from_row == to_row) {
            continue;
        }

        const mano_link_row_pair_t pair =
            mano_link_oriented_pair(layout, from_row, to_row);

        const size_t upper_index =
            pair.first == from_row ? request->from : request->to;

        const size_t lower_index =
            upper_index == request->from ? request->to : request->from;

        mano_link_pair_counts_t *slot = mano_link_pair_slot(stats, pair, true);

        if (slot == NULL) {
            continue;
        }

        ++slot->count;
        mano_link_branch_bump(stats, upper_index, pair.second);

        if (mano_link_centre_x(&cards[upper_index]) ==
            mano_link_centre_x(&cards[lower_index])) {
            ++slot->vertical;
        }
    }

    for (size_t i = 0; i < stats->count_count; ++i) {
        const mano_link_row_pair_t pair = stats->counts[i].pair;

        stats->counts[i].trunk =
            (layout->rows[pair.first].bottom + layout->rows[pair.second].top) *
            0.5F;
    }
}

static bool mano_link_immediately_above(const mano_link_row_layout_t *layout,
                                        int candidate, int upper) {
    const float candidate_centre = layout->rows[candidate].centre;
    const float upper_centre = layout->rows[upper].centre;

    for (size_t i = 0; i < layout->row_count; ++i) {
        if (layout->rows[i].parent == (int)i &&
            layout->rows[i].centre > candidate_centre &&
            layout->rows[i].centre < upper_centre) {
            return false;
        }
    }

    return true;
}

static mano_link_route_t
mano_link_side_branch_route(const mano_link_card_t *upper,
                            const mano_link_card_t *lower, bool faint) {
    const bool rightwards =
        mano_link_centre_x(upper) > mano_link_centre_x(lower);

    const mano_link_anchor_t start =
        mano_link_centre_anchor(upper, mano_link_bottom(upper));

    const mano_link_anchor_t end = {
        .x = rightwards ? lower->x + lower->width : lower->x,
        .y = mano_link_centre_y(lower),
    };

    const mano_link_anchor_t points[3] = {
        start,
        {.x = start.x, .y = end.y},
        end,
    };

    return mano_link_route_make(points, 3U, faint);
}

static mano_link_route_t mano_link_trunk_route(const mano_link_card_t *upper,
                                               const mano_link_card_t *lower,
                                               float trunk, bool faint) {
    const mano_link_anchor_t start =
        mano_link_centre_anchor(upper, mano_link_bottom(upper));

    const mano_link_anchor_t end = mano_link_centre_anchor(lower, lower->y);

    const mano_link_anchor_t points[4] = {
        start,
        {.x = start.x, .y = trunk},
        {.x = end.x, .y = trunk},
        end,
    };

    return mano_link_route_make(points, 4U, faint);
}

mano_link_route_t
mano_link_row_cross_row_route(const mano_link_card_t *cards, size_t card_count,
                              const mano_link_request_t *request,
                              const mano_link_row_layout_t *layout,
                              const mano_link_pair_stats_t *stats) {
    (void)card_count;
    const mano_link_card_t *from = &cards[request->from];
    const mano_link_card_t *to = &cards[request->to];
    const int from_row = layout->card_rows[request->from];
    const int to_row = layout->card_rows[request->to];

    const mano_link_row_pair_t pair =
        mano_link_oriented_pair(layout, from_row, to_row);

    const bool from_upper = pair.first == from_row;
    const mano_link_card_t *upper = from_upper ? from : to;
    const mano_link_card_t *lower = from_upper ? to : from;
    const size_t upper_index = from_upper ? request->from : request->to;

    const bool dominant =
        fabsf(mano_link_centre_x(upper) - mano_link_centre_x(lower)) >
        fabsf(mano_link_centre_y(upper) - mano_link_centre_y(lower));

    const mano_link_pair_counts_t *pair_count =
        mano_link_pair_slot(stats, pair, false);

    const int count = pair_count != NULL ? pair_count->count : 0;
    const int vertical = pair_count != NULL ? pair_count->vertical : 0;

    if (dominant && count - vertical == 1) {
        return mano_link_side_branch_route(upper, lower, request->faint);
    }

    float trunk = pair_count != NULL ? pair_count->trunk : 0.0F;
    int branch_count = 0;

    for (size_t i = 0; i < stats->branch_count; ++i) {
        if (stats->branches[i].upper_index == upper_index &&
            stats->branches[i].lower_row == pair.second) {
            branch_count = stats->branches[i].count;
            break;
        }
    }

    if (branch_count > 1) {
        for (size_t i = 0; i < stats->count_count; ++i) {
            const mano_link_pair_counts_t *candidate = &stats->counts[i];

            if (candidate->pair.second == pair.second &&
                mano_link_immediately_above(layout, candidate->pair.first,
                                            pair.first) &&
                candidate->trunk < trunk) {
                trunk = candidate->trunk;
            }
        }
    }

    mano_link_route_t route =
        mano_link_trunk_route(upper, lower, trunk, request->faint);

    if (!from_upper) {
        mano_link_route_reverse(&route);
    }

    return route;
}

mano_link_route_list_t
mano_link_row_route_all(const mano_link_card_t *cards, size_t card_count,
                        const mano_link_request_t *requests,
                        size_t request_count) {
    mano_link_route_list_t routes = {0};

    bool *participating =
        calloc(card_count > 0 ? card_count : 1U, sizeof(*participating));

    if (participating == NULL) {
        return routes;
    }

    for (size_t i = 0; i < request_count; ++i) {
        if (requests[i].from >= card_count || requests[i].to >= card_count) {
            continue;
        }

        const mano_link_card_t *from = &cards[requests[i].from];
        const mano_link_card_t *to = &cards[requests[i].to];

        if ((from->visible || from->ghost) && (to->visible || to->ghost)) {
            participating[requests[i].from] = true;
            participating[requests[i].to] = true;
        }
    }

    mano_link_row_layout_t layout =
        mano_link_row_build_rows(cards, card_count, participating);

    free(participating);

    mano_link_pair_stats_t stats = {0};

    mano_link_row_collect_pair_stats(cards, card_count, requests, request_count,
                                     &layout, &stats);

    for (size_t i = 0; i < request_count; ++i) {
        const mano_link_request_t *request = &requests[i];

        if (request->from >= card_count || request->to >= card_count ||
            layout.card_rows[request->from] < 0 ||
            layout.card_rows[request->to] < 0) {
            continue;
        }

        const int from_row = layout.card_rows[request->from];
        const int to_row = layout.card_rows[request->to];
        const mano_link_card_t *from = &cards[request->from];
        const mano_link_card_t *to = &cards[request->to];

        mano_link_route_t route =
            from_row == to_row
                ? mano_link_row_direct_route(from, to, request->faint)
                : mano_link_row_cross_row_route(cards, card_count, request,
                                                &layout, &stats);

        if (from_row != to_row || !mano_link_same_row_link(from, to)) {
            mano_link_detour_avoid_cards(&route, cards, card_count,
                                         request->from, request->to);
        }

        if (routes.count == routes.capacity) {
            const size_t next = routes.capacity > 0 ? routes.capacity * 2U : 8U;

            mano_link_route_t *grown =
                realloc(routes.items, next * sizeof(*grown));

            if (grown == NULL) {
                free(route.points);
                break;
            }

            routes.items = grown;
            routes.capacity = next;
        }

        routes.items[routes.count++] = route;
    }

    mano_link_pair_stats_destroy(&stats);
    mano_link_row_layout_destroy(&layout);
    return routes;
}
