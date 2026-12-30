#include "manotete/game/ui/scene_adjacency.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/ui/ui_text.h"

void mano_scene_candidates_destroy(mano_scene_candidates_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

bool mano_scene_has_candidates(const mano_map_t *map_data, size_t scene_index) {
    if (map_data == NULL) {
        return false;
    }

    const size_t count = mano_map_scene_count(map_data);

    for (size_t index = 0U; index < count; ++index) {
        if (index != scene_index &&
            !mano_map_scene_is_adjacent(map_data, scene_index, index)) {
            return true;
        }
    }

    return false;
}

mano_text_result_t mano_scene_candidate_signature(const mano_map_t *map_data,
                                                  size_t scene_index) {
    if (map_data == NULL) {
        return (mano_text_result_t){.status = MANO_ERR_INVALID, .text = NULL};
    }

    char buffer[128];

    int written = snprintf(buffer, sizeof(buffer), "%s|%zu|%zu|",
                           map_data->id != NULL ? map_data->id : "",
                           scene_index, mano_map_scene_count(map_data));

    if (written < 0) {
        return (mano_text_result_t){.status = MANO_ERR_INVALID, .text = NULL};
    }

    size_t size = (size_t)written;
    const mano_scene_t *scene = mano_map_scene_const_at(map_data, scene_index);

    if (scene != NULL) {
        for (size_t index = 0U; index < scene->adjacent.count; ++index) {
            const int more = snprintf(buffer + size, sizeof(buffer) - size,
                                      "%d,", scene->adjacent.items[index]);

            if (more < 0 || (size_t)more >= sizeof(buffer) - size) {
                break;
            }

            size += (size_t)more;
        }
    }

    char *copy = mano_ui_text_duplicate(buffer, size);

    if (copy == NULL) {
        return (mano_text_result_t){.status = MANO_ERR_ALLOC, .text = NULL};
    }

    return (mano_text_result_t){.status = MANO_OK, .text = copy};
}

int mano_scene_candidate_indices(const mano_map_t *map_data, size_t scene_index,
                                 mano_scene_candidates_t *out) {
    if (map_data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    out->count = 0U;
    const size_t count = mano_map_scene_count(map_data);

    for (size_t index = 0U; index < count; ++index) {
        if (index == scene_index ||
            mano_map_scene_is_adjacent(map_data, scene_index, index)) {
            continue;
        }

        if (out->count == out->capacity) {
            const size_t capacity =
                out->capacity == 0U ? 8U : out->capacity * 2U;

            size_t *items = realloc(out->items, capacity * sizeof(*items));

            if (items == NULL) {
                return MANO_ERR_ALLOC;
            }

            out->items = items;
            out->capacity = capacity;
        }

        out->items[out->count++] = index;
    }

    return MANO_OK;
}
