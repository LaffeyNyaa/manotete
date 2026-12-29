#include "manotete/game/ui/map_links.h"

#include <math.h>
#include <stdlib.h>

#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"

void mano_link_route_destroy(mano_link_route_t *route) {
    if (route == NULL) {
        return;
    }

    free(route->points);
    route->points = NULL;
    route->point_count = 0U;
    route->point_capacity = 0U;
}

void mano_link_request_list_destroy(mano_link_request_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_link_segment_list_destroy(mano_link_segment_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

bool mano_map_same_floor(float a, float b) {
    return lroundf(a / MANO_FLOOR_HEIGHT) == lroundf(b / MANO_FLOOR_HEIGHT);
}

static bool lists_scene(const mano_scene_t *scene, size_t index) {
    for (size_t i = 0U; i < scene->adjacent.count; ++i) {
        if (scene->adjacent.items[i] == (int)index) {
            return true;
        }
    }

    return false;
}

static bool on_storey(const mano_scene_t *scene, const mano_link_card_t *card,
                      float floor_y) {
    return card->ghost || mano_map_same_floor(scene->position[1], floor_y);
}

bool mano_map_link_requests(const mano_map_t *map_data, float floor_y,
                            const mano_link_card_t *cards, size_t card_count,
                            mano_link_request_list_t *out) {
    if (map_data == NULL || cards == NULL || out == NULL) {
        return false;
    }

    out->count = 0U;

    const size_t count = map_data->scenes.count < card_count
                             ? map_data->scenes.count
                             : card_count;

    for (size_t from = 0U; from < count; ++from) {
        const mano_scene_t *first = &map_data->scenes.items[from];

        if (!on_storey(first, &cards[from], floor_y)) {
            continue;
        }

        for (size_t to = from + 1U; to < count; ++to) {
            const mano_scene_t *second = &map_data->scenes.items[to];

            if (!on_storey(second, &cards[to], floor_y)) {
                continue;
            }

            if (!lists_scene(first, to) && !lists_scene(second, from)) {
                continue;
            }

            if (out->count == out->capacity) {
                const size_t capacity =
                    out->capacity == 0U ? 8U : out->capacity * 2U;

                mano_link_request_t *items =
                    realloc(out->items, capacity * sizeof(*items));

                if (items == NULL) {
                    return false;
                }

                out->items = items;
                out->capacity = capacity;
            }

            const bool faint =
                !mano_map_same_floor(first->position[1], floor_y) ||
                !mano_map_same_floor(second->position[1], floor_y) ||
                cards[from].ghost || cards[to].ghost;

            out->items[out->count++] =
                (mano_link_request_t){.from = from, .to = to, .faint = faint};
        }
    }

    return true;
}
