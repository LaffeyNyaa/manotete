#include "manotete/game/ui/link_detour.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MANO_LINK_GAP 14.0F
#define MANO_DETOUR_GAP 24.0F

typedef struct mano_anchor_list {
    mano_link_anchor_t *items;
    size_t count;
    size_t capacity;
} mano_anchor_list_t;

typedef struct mano_float_list {
    float *items;
    size_t count;
    size_t capacity;
} mano_float_list_t;

typedef struct mano_card_list {
    mano_link_card_t *items;
    size_t count;
    size_t capacity;
} mano_card_list_t;

static float mano_card_bottom(const mano_link_card_t *card) {
    return card->y + card->height;
}

static void mano_anchor_list_push(mano_anchor_list_t *list,
                                  mano_link_anchor_t point) {
    if (list->count == list->capacity) {
        const size_t next = list->capacity > 0 ? list->capacity * 2U : 12U;
        mano_link_anchor_t *grown = realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        list->items = grown;
        list->capacity = next;
    }

    list->items[list->count++] = point;
}

static void mano_float_list_push(mano_float_list_t *list, float value) {
    if (list->count == list->capacity) {
        const size_t next = list->capacity > 0 ? list->capacity * 2U : 12U;
        float *grown = realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        list->items = grown;
        list->capacity = next;
    }

    list->items[list->count++] = value;
}

static void mano_card_list_push(mano_card_list_t *list, mano_link_card_t card) {
    if (list->count == list->capacity) {
        const size_t next = list->capacity > 0 ? list->capacity * 2U : 8U;
        mano_link_card_t *grown = realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        list->items = grown;
        list->capacity = next;
    }

    list->items[list->count++] = card;
}

static void mano_float_list_sort_unique(mano_float_list_t *list) {
    for (size_t i = 1; i < list->count; ++i) {
        const float value = list->items[i];
        size_t j = i;

        while (j > 0 && list->items[j - 1U] > value) {
            list->items[j] = list->items[j - 1U];
            --j;
        }

        list->items[j] = value;
    }

    size_t unique = 0;

    for (size_t i = 0; i < list->count; ++i) {
        if (unique == 0 || list->items[i] != list->items[unique - 1U]) {
            list->items[unique++] = list->items[i];
        }
    }

    list->count = unique;
}

static bool mano_segment_hits_card(mano_link_anchor_t from,
                                   mano_link_anchor_t to,
                                   const mano_link_card_t *card) {
    if (from.y == to.y) {
        const float left = from.x < to.x ? from.x : to.x;
        const float right = from.x > to.x ? from.x : to.x;

        return from.y > card->y && from.y < mano_card_bottom(card) &&
               right > card->x && left < card->x + card->width;
    }

    if (from.x == to.x) {
        const float top = from.y < to.y ? from.y : to.y;
        const float bottom = from.y > to.y ? from.y : to.y;

        return from.x > card->x && from.x < card->x + card->width &&
               bottom > card->y && top < mano_card_bottom(card);
    }

    return false;
}

static bool mano_path_clears_cards(const mano_link_anchor_t *points,
                                   size_t count,
                                   const mano_link_card_t *obstacles,
                                   size_t obstacle_count) {
    for (size_t i = 1; i < count; ++i) {
        for (size_t j = 0; j < obstacle_count; ++j) {
            if (mano_segment_hits_card(points[i - 1U], points[i],
                                       &obstacles[j])) {
                return false;
            }
        }
    }

    return true;
}

void mano_link_detour_append_anchor(const mano_link_route_t *route,
                                    mano_link_anchor_t point) {
    if (route->point_count == 0) {
        mano_link_detour_append_detour(route, &point, 1U);
        return;
    }

    const mano_link_anchor_t last = route->points[route->point_count - 1U];

    if (last.x == point.x && last.y == point.y) {
        return;
    }

    if (route->point_count >= 2) {
        const mano_link_anchor_t previous =
            route->points[route->point_count - 2U];

        const bool vertical =
            previous.x == last.x && last.x == point.x &&
            (point.y - last.y) * (last.y - previous.y) >= 0.0F;

        const bool horizontal =
            previous.y == last.y && last.y == point.y &&
            (point.x - last.x) * (last.x - previous.x) >= 0.0F;

        if (vertical || horizontal) {
            route->points[route->point_count - 1U] = point;
            return;
        }
    }

    mano_link_detour_append_detour(route, &point, 1U);
}

void mano_link_detour_append_detour(mano_link_route_t *route,
                                    const mano_link_anchor_t *path,
                                    size_t count) {
    for (size_t i = 0; i < count; ++i) {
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

        route->points[route->point_count++] = path[i];
    }
}

static bool mano_detour_corner(mano_link_anchor_t start,
                               mano_link_anchor_t corner,
                               mano_link_anchor_t finish,
                               const mano_link_card_t *hit, size_t hit_count,
                               const mano_link_card_t *obstacles,
                               size_t obstacle_count, mano_anchor_list_t *out) {
    mano_float_list_t xs = {0};
    mano_float_list_t ys = {0};
    mano_float_list_push(&xs, corner.x);
    mano_float_list_push(&ys, corner.y);

    for (size_t i = 0; i < hit_count; ++i) {
        mano_float_list_push(&xs, hit[i].x - MANO_LINK_GAP);
        mano_float_list_push(&xs, hit[i].x + hit[i].width + MANO_LINK_GAP);
        mano_float_list_push(&ys, hit[i].y - MANO_LINK_GAP);
        mano_float_list_push(&ys, mano_card_bottom(&hit[i]) + MANO_LINK_GAP);
    }

    mano_float_list_sort_unique(&xs);
    mano_float_list_sort_unique(&ys);

    bool found = false;
    float best_cost = FLT_MAX;

    for (size_t xi = 0; xi < xs.count; ++xi) {
        for (size_t yi = 0; yi < ys.count; ++yi) {
            const float x = xs.items[xi];
            const float y = ys.items[yi];

            const mano_link_anchor_t candidates[2][5] = {
                {
                    start,
                    {.x = x, .y = start.y},
                    {.x = x, .y = y},
                    {.x = finish.x, .y = y},
                    finish,
                },
                {
                    start,
                    {.x = start.x, .y = y},
                    {.x = x, .y = y},
                    {.x = x, .y = finish.y},
                    finish,
                },
            };

            for (size_t c = 0; c < 2; ++c) {
                float cost = 0.0F;

                for (size_t k = 1; k < 5; ++k) {
                    cost +=
                        fabsf(candidates[c][k].x - candidates[c][k - 1U].x) +
                        fabsf(candidates[c][k].y - candidates[c][k - 1U].y);
                }

                if (cost < best_cost &&
                    mano_path_clears_cards(candidates[c], 5, obstacles,
                                           obstacle_count)) {
                    best_cost = cost;
                    out->count = 0;

                    for (size_t k = 0; k < 5; ++k) {
                        mano_anchor_list_push(out, candidates[c][k]);
                    }

                    found = true;
                }
            }
        }
    }

    free(xs.items);
    free(ys.items);
    return found;
}

static void mano_route_obstacles(const mano_link_card_t *cards,
                                 size_t card_count, size_t from, size_t to,
                                 mano_card_list_t *out) {
    for (size_t i = 0; i < card_count; ++i) {
        if (i != from && i != to && (cards[i].visible || cards[i].ghost)) {
            mano_card_list_push(out, cards[i]);
        }
    }
}

static void mano_detour_offsets(const mano_link_card_t *hit, size_t hit_count,
                                bool horizontal, mano_float_list_t *out) {
    for (size_t i = 0; i < hit_count; ++i) {
        if (horizontal) {
            mano_float_list_push(out, hit[i].y - MANO_DETOUR_GAP);

            mano_float_list_push(out,
                                 mano_card_bottom(&hit[i]) + MANO_DETOUR_GAP);
        } else {
            mano_float_list_push(out, hit[i].x - MANO_LINK_GAP);
            mano_float_list_push(out, hit[i].x + hit[i].width + MANO_LINK_GAP);
        }
    }
}

static bool mano_best_detour(mano_link_anchor_t start,
                             mano_link_anchor_t finish, bool horizontal,
                             const mano_float_list_t *offsets,
                             const mano_link_card_t *obstacles,
                             size_t obstacle_count, mano_anchor_list_t *out) {
    bool found = false;
    float best_cost = FLT_MAX;

    for (size_t i = 0; i < offsets->count; ++i) {
        const float offset = offsets->items[i];

        const mano_link_anchor_t first = {
            .x = horizontal ? start.x : offset,
            .y = horizontal ? offset : start.y,
        };

        const mano_link_anchor_t second = {
            .x = horizontal ? finish.x : offset,
            .y = horizontal ? offset : finish.y,
        };

        const mano_link_anchor_t candidate[4] = {start, first, second, finish};
        const float cost = fabsf(offset - (horizontal ? start.y : start.x));

        if (cost < best_cost &&
            mano_path_clears_cards(candidate, 4, obstacles, obstacle_count)) {
            best_cost = cost;
            out->count = 0;

            for (size_t k = 0; k < 4; ++k) {
                mano_anchor_list_push(out, candidate[k]);
            }

            found = true;
        }
    }

    return found;
}

static bool mano_early_turn(mano_link_anchor_t start, mano_link_anchor_t end,
                            float shift, const mano_link_card_t *hit,
                            size_t hit_count, const mano_link_card_t *obstacles,
                            size_t obstacle_count, mano_anchor_list_t *out) {
    mano_float_list_t offsets = {0};

    for (size_t i = 0; i < hit_count; ++i) {
        mano_float_list_push(&offsets, hit[i].x - MANO_LINK_GAP);
        mano_float_list_push(&offsets, hit[i].x + hit[i].width + MANO_LINK_GAP);
    }

    const mano_link_anchor_t turn = {.x = start.x, .y = start.y + shift};
    bool found = false;
    float best_cost = FLT_MAX;

    for (size_t i = 0; i < offsets.count; ++i) {
        const float offset = offsets.items[i];

        const mano_link_anchor_t candidate[4] = {
            start,
            turn,
            {.x = offset, .y = turn.y},
            {.x = offset, .y = end.y},
        };

        const float cost = fabsf(offset - start.x);

        if (cost < best_cost &&
            mano_path_clears_cards(candidate, 4, obstacles, obstacle_count)) {
            best_cost = cost;
            out->count = 0;

            for (size_t k = 0; k < 4; ++k) {
                mano_anchor_list_push(out, candidate[k]);
            }

            found = true;
        }
    }

    free(offsets.items);
    return found;
}

bool mano_link_detour_apply_hop(const mano_link_route_t *route,
                                mano_link_anchor_t *original,
                                size_t original_count, size_t i,
                                mano_link_anchor_t start,
                                mano_link_anchor_t end, float shift,
                                const mano_link_card_t *hit, size_t hit_count,
                                const mano_link_card_t *obstacles,
                                size_t obstacle_count) {
    mano_anchor_list_t hop = {0};

    if (!mano_early_turn(start, end, shift, hit, hit_count, obstacles,
                         obstacle_count, &hop)) {
        free(hop.items);
        return false;
    }

    mano_link_detour_append_detour(route, hop.items, hop.count);

    if (i < original_count && hop.count > 0) {
        original[i].x = hop.items[hop.count - 1U].x;
    }

    free(hop.items);
    return true;
}

bool mano_link_detour_corner_route(
    const mano_link_route_t *route, const mano_link_anchor_t *original,
    size_t original_count, size_t i, mano_link_anchor_t start,
    mano_link_anchor_t end, const mano_link_card_t *hit, size_t hit_count,
    const mano_link_card_t *obstacles, size_t obstacle_count) {
    if (i + 1U >= original_count) {
        return false;
    }

    const mano_link_anchor_t next = original[i + 1U];

    if ((end.x == next.x) == (end.y == next.y)) {
        return false;
    }

    mano_card_list_t corner_hits = {0};

    for (size_t k = 0; k < hit_count; ++k) {
        mano_card_list_push(&corner_hits, hit[k]);
    }

    for (size_t k = 0; k < obstacle_count; ++k) {
        if (mano_segment_hits_card(end, next, &obstacles[k])) {
            mano_card_list_push(&corner_hits, obstacles[k]);
        }
    }

    mano_anchor_list_t corner = {0};

    const bool found = mano_detour_corner(start, end, next, corner_hits.items,
                                          corner_hits.count, obstacles,
                                          obstacle_count, &corner);

    if (found) {
        mano_link_detour_append_detour(route, corner.items, corner.count);
    }

    free(corner.items);
    free(corner_hits.items);
    return found;
}

void mano_link_detour_avoid_cards(mano_link_route_t *route,
                                  const mano_link_card_t *cards,
                                  size_t card_count, size_t from, size_t to) {
    mano_card_list_t obstacles = {0};
    mano_route_obstacles(cards, card_count, from, to, &obstacles);

    if (obstacles.count == 0 || route->point_count == 0) {
        free(obstacles.items);
        return;
    }

    mano_link_anchor_t *original =
        malloc(route->point_count * sizeof(*original));

    if (original == NULL) {
        free(obstacles.items);
        return;
    }

    memcpy(original, route->points, route->point_count * sizeof(*original));
    const size_t original_count = route->point_count;
    route->point_count = 0;
    mano_link_detour_append_anchor(route, original[0]);

    for (size_t i = 1; i < original_count; ++i) {
        mano_link_anchor_t start = original[i - 1U];
        const mano_link_anchor_t end = original[i];
        mano_card_list_t hit = {0};

        for (size_t k = 0; k < obstacles.count; ++k) {
            if (mano_segment_hits_card(start, end, &obstacles.items[k])) {
                mano_card_list_push(&hit, obstacles.items[k]);
            }
        }

        if (hit.count == 0) {
            mano_link_detour_append_anchor(route, end);
            free(hit.items);
            continue;
        }

        const bool horizontal = start.y == end.y;
        const float delta = horizontal ? end.x - start.x : end.y - start.y;
        const float direction = delta >= 0.0F ? 1.0F : -1.0F;

        const float lead = MANO_LINK_GAP < fabsf(delta) * 0.25F
                               ? MANO_LINK_GAP
                               : fabsf(delta) * 0.25F;

        const float shift = direction * lead;

        const bool early = !horizontal && i + 1U < original_count &&
                           original[i + 1U].y == end.y;

        if (early &&
            mano_link_detour_apply_hop(route, original, original_count, i,
                                       start, end, shift, hit.items, hit.count,
                                       obstacles.items, obstacles.count)) {
            free(hit.items);
            continue;
        }

        if (i == 1) {
            if (horizontal) {
                start.x += shift;
            } else {
                start.y += shift;
            }
        }

        const bool last = i + 1U == original_count;
        mano_link_anchor_t finish = end;

        if (last) {
            if (horizontal) {
                finish.x -= shift;
            } else {
                finish.y -= shift;
            }
        }

        mano_float_list_t offsets = {0};
        mano_detour_offsets(hit.items, hit.count, horizontal, &offsets);
        mano_anchor_list_t best = {0};

        if (mano_best_detour(start, finish, horizontal, &offsets,
                             obstacles.items, obstacles.count, &best)) {
            mano_link_detour_append_detour(route, best.items, best.count);
            mano_link_detour_append_anchor(route, end);
            free(best.items);
            free(offsets.items);
            free(hit.items);
            continue;
        }

        free(best.items);
        free(offsets.items);

        if (mano_link_detour_corner_route(route, original, original_count, i,
                                          start, end, hit.items, hit.count,
                                          obstacles.items, obstacles.count)) {
            ++i;
        } else {
            mano_link_detour_append_anchor(route, end);
        }

        free(hit.items);
    }

    free(original);
    free(obstacles.items);
}
