#include "manotete/game/ui/map_link_raster.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct mano_raster_span {
    int begin;
    int end;
} mano_raster_span_t;

typedef struct mano_raster_leg {
    int left;
    int top;
    int right;
    int bottom;
    bool faint;
} mano_raster_leg_t;

typedef struct mano_raster_run_key {
    int left;
    int width;
    bool faint;
} mano_raster_run_key_t;

typedef struct mano_raster_row_span {
    int first;
    int last;
} mano_raster_row_span_t;

typedef struct mano_raster_group {
    mano_raster_run_key_t key;
    mano_raster_row_span_t *rows;
    size_t row_count;
    size_t row_capacity;
} mano_raster_group_t;

typedef struct mano_raster_groups {
    mano_raster_group_t *items;
    size_t count;
    size_t capacity;
} mano_raster_groups_t;

static int rounded(float value) { return (int)lroundf(value); }

static bool leg_rectangle(int from_x, int from_y, int to_x, int to_y,
                          bool faint, mano_raster_leg_t *out) {
    if (from_y == to_y) {
        *out = (mano_raster_leg_t){
            .left = from_x < to_x ? from_x : to_x,
            .top = from_y - 1,
            .right = (from_x > to_x ? from_x : to_x) + 1,
            .bottom = from_y + 1,
            .faint = faint,
        };

        return true;
    }

    if (from_x == to_x) {
        *out = (mano_raster_leg_t){
            .left = from_x - 1,
            .top = from_y < to_y ? from_y : to_y,
            .right = from_x + 1,
            .bottom = (from_y > to_y ? from_y : to_y) + 1,
            .faint = faint,
        };

        return true;
    }

    return false;
}

static int compare_spans(const void *a, const void *b) {
    const mano_raster_span_t *left = a;
    const mano_raster_span_t *right = b;

    if (left->begin != right->begin) {
        return left->begin < right->begin ? -1 : 1;
    }

    if (left->end != right->end) {
        return left->end < right->end ? -1 : 1;
    }

    return 0;
}

static int compare_ints(const void *a, const void *b) {
    const int left = *(const int *)a;
    const int right = *(const int *)b;
    return left < right ? -1 : (left > right ? 1 : 0);
}

static bool span_list_push(mano_raster_span_t **items, size_t *count,
                           size_t *capacity, mano_raster_span_t value) {
    if (*count == *capacity) {
        const size_t next = *capacity == 0U ? 8U : *capacity * 2U;
        mano_raster_span_t *block = realloc(*items, next * sizeof(*block));

        if (block == NULL) {
            return false;
        }

        *items = block;
        *capacity = next;
    }

    (*items)[(*count)++] = value;
    return true;
}

static bool normalize_spans(mano_raster_span_t **items, size_t *count) {
    if (*count == 0U) {
        return true;
    }

    qsort(*items, *count, sizeof(**items), compare_spans);
    size_t written = 0U;

    for (size_t index = 0U; index < *count; ++index) {
        const mano_raster_span_t value = (*items)[index];

        if (written > 0U && value.begin <= (*items)[written - 1U].end) {
            if (value.end > (*items)[written - 1U].end) {
                (*items)[written - 1U].end = value.end;
            }
        } else {
            (*items)[written++] = value;
        }
    }

    *count = written;
    return true;
}

static bool subtract_spans(const mano_raster_span_t *base, size_t base_count,
                           const mano_raster_span_t *cut, size_t cut_count,
                           mano_raster_span_t **out, size_t *out_count,
                           size_t *out_capacity) {
    for (size_t index = 0U; index < base_count; ++index) {
        int begin = base[index].begin;
        const int end = base[index].end;

        for (size_t other = 0U; other < cut_count; ++other) {
            if (cut[other].end <= begin) {
                continue;
            }

            if (cut[other].begin >= end) {
                break;
            }

            if (cut[other].begin > begin &&
                !span_list_push(out, out_count, out_capacity,
                                (mano_raster_span_t){
                                    .begin = begin, .end = cut[other].begin})) {
                return false;
            }

            if (cut[other].end > begin) {
                begin = cut[other].end;
            }

            if (begin >= end) {
                break;
            }
        }

        if (begin < end &&
            !span_list_push(out, out_count, out_capacity,
                            (mano_raster_span_t){.begin = begin, .end = end})) {
            return false;
        }
    }

    return true;
}

static void groups_destroy(mano_raster_groups_t *groups) {
    if (groups == NULL) {
        return;
    }

    for (size_t index = 0U; index < groups->count; ++index) {
        free(groups->items[index].rows);
    }

    free(groups->items);
    groups->items = NULL;
    groups->count = 0U;
    groups->capacity = 0U;
}

static bool group_add(mano_raster_groups_t *groups, mano_raster_run_key_t key,
                      int first, int last) {
    for (size_t index = 0U; index < groups->count; ++index) {
        mano_raster_group_t *group = &groups->items[index];

        if (group->key.left != key.left || group->key.width != key.width ||
            group->key.faint != key.faint) {
            continue;
        }

        if (group->row_count > 0U &&
            first <= group->rows[group->row_count - 1U].last + 1) {
            if (last > group->rows[group->row_count - 1U].last) {
                group->rows[group->row_count - 1U].last = last;
            }
        } else {
            if (group->row_count == group->row_capacity) {
                const size_t capacity =
                    group->row_capacity == 0U ? 8U : group->row_capacity * 2U;

                mano_raster_row_span_t *rows =
                    realloc(group->rows, capacity * sizeof(*rows));

                if (rows == NULL) {
                    return false;
                }

                group->rows = rows;
                group->row_capacity = capacity;
            }

            group->rows[group->row_count++] =
                (mano_raster_row_span_t){.first = first, .last = last};
        }

        return true;
    }

    if (groups->count == groups->capacity) {
        const size_t capacity =
            groups->capacity == 0U ? 8U : groups->capacity * 2U;

        mano_raster_group_t *items =
            realloc(groups->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        groups->items = items;
        groups->capacity = capacity;
    }

    mano_raster_group_t *group = &groups->items[groups->count++];
    memset(group, 0, sizeof(*group));
    group->key = key;
    return group_add(groups, key, first, last);
}

mano_link_segment_list_t
mano_map_build_segments(const mano_link_route_t *routes, size_t route_count) {
    mano_link_segment_list_t result = {0};
    mano_raster_leg_t *legs = NULL;
    size_t leg_count = 0U;
    size_t leg_capacity = 0U;
    int *boundaries = NULL;
    size_t boundary_count = 0U;
    size_t boundary_capacity = 0U;

    for (size_t index = 0U; index < route_count; ++index) {
        const mano_link_route_t *route = &routes[index];

        for (size_t point = 1U; point < route->point_count; ++point) {
            mano_raster_leg_t leg;

            if (!leg_rectangle(rounded(route->points[point - 1U].x),
                               rounded(route->points[point - 1U].y),
                               rounded(route->points[point].x),
                               rounded(route->points[point].y), route->faint,
                               &leg)) {
                continue;
            }

            if (leg_count == leg_capacity) {
                const size_t capacity =
                    leg_capacity == 0U ? 8U : leg_capacity * 2U;

                mano_raster_leg_t *block =
                    realloc(legs, capacity * sizeof(*block));

                if (block == NULL) {
                    goto cleanup;
                }

                legs = block;
                leg_capacity = capacity;
            }

            legs[leg_count++] = leg;

            const int edges[2] = {leg.top, leg.bottom};

            for (size_t edge = 0U; edge < 2U; ++edge) {
                if (boundary_count == boundary_capacity) {
                    const size_t capacity =
                        boundary_capacity == 0U ? 16U : boundary_capacity * 2U;

                    int *block = realloc(boundaries, capacity * sizeof(*block));

                    if (block == NULL) {
                        goto cleanup;
                    }

                    boundaries = block;
                    boundary_capacity = capacity;
                }

                boundaries[boundary_count++] = edges[edge];
            }
        }
    }

    if (leg_count == 0U || boundary_count == 0U) {
        goto cleanup;
    }

    qsort(boundaries, boundary_count, sizeof(*boundaries), compare_ints);
    size_t unique = 0U;

    for (size_t index = 0U; index < boundary_count; ++index) {
        if (unique == 0U || boundaries[index] != boundaries[unique - 1U]) {
            boundaries[unique++] = boundaries[index];
        }
    }

    boundary_count = unique;
    mano_raster_groups_t groups = {0};

    for (size_t band = 0U; band + 1U < boundary_count; ++band) {
        const int first = boundaries[band];
        const int last = boundaries[band + 1U];
        mano_raster_span_t *solid = NULL;
        mano_raster_span_t *faint = NULL;
        size_t solid_count = 0U;
        size_t solid_capacity = 0U;
        size_t faint_count = 0U;
        size_t faint_capacity = 0U;
        bool ok = true;

        for (size_t index = 0U; index < leg_count; ++index) {
            const mano_raster_leg_t *leg = &legs[index];

            if (leg->top > first || leg->bottom < last) {
                continue;
            }

            const mano_raster_span_t value = {.begin = leg->left,
                                              .end = leg->right};

            ok &= leg->faint ? span_list_push(&faint, &faint_count,
                                              &faint_capacity, value)
                             : span_list_push(&solid, &solid_count,
                                              &solid_capacity, value);
        }

        ok &= normalize_spans(&solid, &solid_count);
        ok &= normalize_spans(&faint, &faint_count);

        mano_raster_span_t *faint_runs = NULL;
        size_t faint_runs_count = 0U;
        size_t faint_runs_capacity = 0U;

        ok &=
            subtract_spans(faint, faint_count, solid, solid_count, &faint_runs,
                           &faint_runs_count, &faint_runs_capacity);

        if (ok) {
            for (size_t index = 0U; index < solid_count; ++index) {
                ok &= group_add(
                    &groups,
                    (mano_raster_run_key_t){.left = solid[index].begin,
                                            .width = solid[index].end -
                                                     solid[index].begin,
                                            .faint = false},
                    first, last - 1);
            }

            for (size_t index = 0U; index < faint_runs_count; ++index) {
                ok &= group_add(
                    &groups,
                    (mano_raster_run_key_t){.left = faint_runs[index].begin,
                                            .width = faint_runs[index].end -
                                                     faint_runs[index].begin,
                                            .faint = true},
                    first, last - 1);
            }
        }

        free(faint_runs);
        free(solid);
        free(faint);

        if (!ok) {
            groups_destroy(&groups);
            goto cleanup;
        }
    }

    for (size_t index = 0U; index < groups.count; ++index) {
        const mano_raster_group_t *group = &groups.items[index];

        for (size_t row = 0U; row < group->row_count; ++row) {
            if (result.count == result.capacity) {
                const size_t capacity =
                    result.capacity == 0U ? 8U : result.capacity * 2U;

                mano_link_segment_t *items =
                    realloc(result.items, capacity * sizeof(*items));

                if (items == NULL) {
                    groups_destroy(&groups);
                    goto cleanup;
                }

                result.items = items;
                result.capacity = capacity;
            }

            result.items[result.count++] = (mano_link_segment_t){
                .left = group->key.left,
                .top = group->rows[row].first,
                .width = group->key.width,
                .height = group->rows[row].last - group->rows[row].first + 1,
                .faint = group->key.faint,
            };
        }
    }

    groups_destroy(&groups);

cleanup:
    free(legs);

    free(boundaries);
    return result;
}
