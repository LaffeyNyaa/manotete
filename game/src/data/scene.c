#include "manotete/game/data/scene.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/text.h"

// Releases the entries one scene's adjacency list owns and clears the list.
static void adjacent_clear(mano_scene_index_list_t *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

// Grows the adjacency list to hold `needed` entries.
static mano_status_t adjacent_reserve(mano_scene_index_list_t *list,
                                      size_t needed) {
    if (needed <= list->capacity) {
        return MANO_OK;
    }

    size_t capacity = list->capacity != 0U ? list->capacity : 4U;

    while (capacity < needed) {
        capacity *= 2U;
    }

    int *grown = realloc(list->items, capacity * sizeof(int));

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    list->items = grown;
    list->capacity = capacity;
    return MANO_OK;
}

mano_status_t mano_scene_init(mano_scene_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_scene_t){0};
    return MANO_OK;
}

void mano_scene_destroy(mano_scene_t *scene) {
    if (scene == NULL) {
        return;
    }

    mano_text_release(&scene->name);
    mano_text_release(&scene->image);
    mano_text_release(&scene->music_id);
    adjacent_clear(&scene->adjacent);
    *scene = (mano_scene_t){0};
}

mano_status_t mano_scene_clone(const mano_scene_t *source, mano_scene_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_scene_t){0};
    out->position[0] = source->position[0];
    out->position[1] = source->position[1];
    out->position[2] = source->position[2];
    out->yaw = source->yaw;
    out->indoor_echo = source->indoor_echo;

    mano_status_t status = mano_text_clone(source->name, &out->name);

    if (status == MANO_OK) {
        status = mano_text_clone(source->image, &out->image);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->music_id, &out->music_id);
    }

    if (status == MANO_OK && source->adjacent.count != 0U) {
        status = adjacent_reserve(&out->adjacent, source->adjacent.count);

        if (status == MANO_OK) {
            memcpy(out->adjacent.items, source->adjacent.items,
                   source->adjacent.count * sizeof(int));

            out->adjacent.count = source->adjacent.count;
        }
    }

    if (status != MANO_OK) {
        mano_scene_destroy(out);
    }

    return status;
}

size_t mano_scene_adjacent_count(const mano_scene_t *scene) {
    return scene != NULL ? scene->adjacent.count : 0U;
}

int mano_scene_adjacent_at(const mano_scene_t *scene, size_t index) {
    if (scene == NULL || index >= scene->adjacent.count) {
        return -1;
    }

    return scene->adjacent.items[index];
}

bool mano_scene_is_adjacent(const mano_scene_t *scene, size_t other) {
    if (scene == NULL) {
        return false;
    }

    const int value = (int)other;

    for (size_t index = 0U; index < scene->adjacent.count; ++index) {
        if (scene->adjacent.items[index] == value) {
            return true;
        }
    }

    return false;
}

void mano_scene_add_adjacent(mano_scene_t *scene, size_t other) {
    if (scene == NULL || mano_scene_is_adjacent(scene, other)) {
        return;
    }

    if (adjacent_reserve(&scene->adjacent, scene->adjacent.count + 1U) !=
        MANO_OK) {
        return;
    }

    scene->adjacent.items[scene->adjacent.count] = (int)other;
    scene->adjacent.count += 1U;
}

void mano_scene_remove_adjacent(mano_scene_t *scene, size_t other) {
    if (scene == NULL) {
        return;
    }

    const int value = (int)other;
    size_t index = 0U;

    while (index < scene->adjacent.count) {
        if (scene->adjacent.items[index] != value) {
            ++index;
            continue;
        }

        const size_t tail = scene->adjacent.count - index - 1U;

        if (tail != 0U) {
            memmove(&scene->adjacent.items[index],
                    &scene->adjacent.items[index + 1U], tail * sizeof(int));
        }

        scene->adjacent.count -= 1U;
    }
}

void mano_scene_move_adjacent(mano_scene_t *scene, size_t from, size_t to) {
    if (scene == NULL) {
        return;
    }

    const size_t count = scene->adjacent.count;

    if (from >= count || to >= count || from == to) {
        return;
    }

    const int moved = scene->adjacent.items[from];

    if (from < to) {
        memmove(&scene->adjacent.items[from], &scene->adjacent.items[from + 1U],
                (to - from) * sizeof(int));
    } else {
        memmove(&scene->adjacent.items[to + 1U], &scene->adjacent.items[to],
                (from - to) * sizeof(int));
    }

    scene->adjacent.items[to] = moved;
}
