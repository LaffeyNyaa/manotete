#include "manotete/game/data/map.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"
#include "manotete/game/data/text.h"

static void music_track_destroy(mano_music_track_t *track) {
    if (track == NULL) {
        return;
    }

    mano_text_release(&track->id);
    mano_text_release(&track->name);
    mano_text_release(&track->rel);
    *track = (mano_music_track_t){0};
}

static mano_status_t music_track_clone(const mano_music_track_t *source,
                                       mano_music_track_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_music_track_t){0};
    out->gain = source->gain;
    out->global = source->global;

    mano_status_t status = mano_text_clone(source->id, &out->id);

    if (status == MANO_OK) {
        status = mano_text_clone(source->name, &out->name);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->rel, &out->rel);
    }

    if (status != MANO_OK) {
        music_track_destroy(out);
    }

    return status;
}

static void scene_list_release(mano_scene_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        mano_scene_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_scene_list_t){NULL, 0U, 0U};
}

static void music_list_release(mano_music_track_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        music_track_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_music_track_list_t){NULL, 0U, 0U};
}

mano_status_t mano_map_init(mano_map_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_map_t){0};
    return MANO_OK;
}

void mano_map_destroy(mano_map_t *map_data) {
    if (map_data == NULL) {
        return;
    }

    mano_text_release(&map_data->id);
    mano_text_release(&map_data->name);
    mano_text_release(&map_data->thumbnail);
    mano_text_release(&map_data->background);
    scene_list_release(&map_data->scenes);
    music_list_release(&map_data->musics);
    *map_data = (mano_map_t){0};
}

mano_status_t mano_map_clone(const mano_map_t *source, mano_map_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    (void)mano_map_init(out);
    out->has_spawn_scene = source->has_spawn_scene;
    out->spawn_scene = source->spawn_scene;

    mano_status_t status = mano_text_clone(source->id, &out->id);

    if (status == MANO_OK) {
        status = mano_text_clone(source->name, &out->name);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->thumbnail, &out->thumbnail);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->background, &out->background);
    }

    if (status == MANO_OK) {
        status = mano_list_reserve((void **)&out->scenes.items,
                                   &out->scenes.capacity, source->scenes.count,
                                   sizeof(mano_scene_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->scenes.count;
         ++index) {
        mano_scene_t copy;

        status = mano_scene_clone(&source->scenes.items[index], &copy);

        if (status == MANO_OK) {
            out->scenes.items[out->scenes.count] = copy;
            out->scenes.count += 1U;
        }
    }

    if (status == MANO_OK) {
        status = mano_list_reserve((void **)&out->musics.items,
                                   &out->musics.capacity, source->musics.count,
                                   sizeof(mano_music_track_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->musics.count;
         ++index) {
        mano_music_track_t copy;

        status = music_track_clone(&source->musics.items[index], &copy);

        if (status == MANO_OK) {
            out->musics.items[out->musics.count] = copy;
            out->musics.count += 1U;
        }
    }

    if (status != MANO_OK) {
        mano_map_destroy(out);
    }

    return status;
}

int mano_map_scene_add(mano_map_t *map_data, const char *name, size_t name_size,
                       mano_scene_placement_t placement) {
    if (map_data == NULL ||
        mano_list_reserve(
            (void **)&map_data->scenes.items, &map_data->scenes.capacity,
            map_data->scenes.count + 1U, sizeof(mano_scene_t)) != MANO_OK) {
        return -1;
    }

    mano_scene_t scene_data;

    mano_status_t status = mano_scene_init(&scene_data);

    if (status == MANO_OK) {
        status = mano_text_assign(&scene_data.name, name, name_size);
    }

    if (status == MANO_OK) {
        scene_data.position[0] = placement.position[0];
        scene_data.position[1] = placement.position[1];
        scene_data.position[2] = placement.position[2];
        scene_data.yaw = placement.yaw;
        map_data->scenes.items[map_data->scenes.count] = scene_data;
        map_data->scenes.count += 1U;
        return (int)(map_data->scenes.count - 1U);
    }

    mano_scene_destroy(&scene_data);
    return -1;
}

// Rewrites one scene's adjacency list after scene `removed` is gone: entries
// naming it are dropped and later entries shift down by one.
static void adjacent_reindex(mano_scene_t *scene, size_t removed) {
    size_t kept = 0U;

    for (size_t entry = 0U; entry < scene->adjacent.count; ++entry) {
        const int other = scene->adjacent.items[entry];

        if (other < 0 || (size_t)other == removed) {
            continue;
        }

        const int shifted = (size_t)other > removed ? other - 1 : other;

        scene->adjacent.items[kept] = shifted;
        kept += 1U;
    }

    scene->adjacent.count = kept;
}

void mano_map_scene_remove(mano_map_t *map_data, size_t index) {
    if (map_data == NULL || index >= map_data->scenes.count) {
        return;
    }

    mano_scene_destroy(&map_data->scenes.items[index]);

    mano_list_remove_at(map_data->scenes.items, &map_data->scenes.count, index,
                        sizeof(mano_scene_t));

    const size_t remaining = map_data->scenes.count;

    for (size_t scene_index = 0U; scene_index < remaining; ++scene_index) {
        mano_scene_t *scene_data = &map_data->scenes.items[scene_index];

        if (scene_data->adjacent.count != 0U) {
            adjacent_reindex(scene_data, index);
        }
    }

    if (map_data->has_spawn_scene && (size_t)map_data->spawn_scene == index) {
        map_data->has_spawn_scene = remaining != 0U;
        map_data->spawn_scene = 0;
    } else if (map_data->has_spawn_scene &&
               (size_t)map_data->spawn_scene > index) {
        --map_data->spawn_scene;
    }

    if (map_data->has_spawn_scene &&
        (size_t)map_data->spawn_scene >= remaining) {
        if (remaining == 0U) {
            map_data->has_spawn_scene = false;
            map_data->spawn_scene = 0;
        } else {
            map_data->spawn_scene = (int)remaining - 1;
        }
    }
}

// Orders storey levels ascending for the floor list.
static int levels_compare(const void *left, const void *right) {
    const int left_value = *(const int *)left;
    const int right_value = *(const int *)right;

    if (left_value < right_value) {
        return -1;
    }

    return left_value > right_value ? 1 : 0;
}

mano_status_t mano_map_floors(const mano_map_t *map_data,
                              mano_floor_list_t *out) {
    if (map_data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_floor_list_t){NULL, 0U, 0U};

    const size_t scene_count = map_data->scenes.count;

    if (scene_count == 0U) {
        return MANO_OK;
    }

    int *levels = malloc(scene_count * sizeof(int));

    if (levels == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t level_count = 0U;

    for (size_t index = 0U; index < scene_count; ++index) {
        const mano_scene_t *scene_data = &map_data->scenes.items[index];

        levels[level_count] =
            (int)lroundf(scene_data->position[1] / MANO_FLOOR_HEIGHT);

        ++level_count;
    }

    qsort(levels, level_count, sizeof(int), levels_compare);

    float *floors = malloc(level_count * sizeof(float));

    if (floors == NULL) {
        free(levels);
        return MANO_ERR_ALLOC;
    }

    size_t floor_count = 0U;
    int previous = 0;
    bool has_previous = false;

    for (size_t index = 0U; index < level_count; ++index) {
        const int level = levels[index];

        if (has_previous && level == previous) {
            continue;
        }

        floors[floor_count] = (float)level * MANO_FLOOR_HEIGHT;
        floor_count += 1U;
        previous = level;
        has_previous = true;
    }

    free(levels);
    out->items = floors;
    out->count = floor_count;
    out->capacity = level_count;
    return MANO_OK;
}

int mano_map_music_add(mano_map_t *map_data, const mano_music_track_t *track) {
    if (map_data == NULL || track == NULL ||
        mano_list_reserve((void **)&map_data->musics.items,
                          &map_data->musics.capacity,
                          map_data->musics.count + 1U,
                          sizeof(mano_music_track_t)) != MANO_OK) {
        return -1;
    }

    mano_music_track_t copy;
    const mano_status_t status = music_track_clone(track, &copy);

    if (status != MANO_OK) {
        return -1;
    }

    map_data->musics.items[map_data->musics.count] = copy;
    map_data->musics.count += 1U;
    return (int)(map_data->musics.count - 1U);
}

void mano_map_music_remove(mano_map_t *map_data, size_t index) {
    if (map_data == NULL || index >= map_data->musics.count) {
        return;
    }

    music_track_destroy(&map_data->musics.items[index]);

    mano_list_remove_at(map_data->musics.items, &map_data->musics.count, index,
                        sizeof(mano_music_track_t));
}

bool mano_map_music_index(const mano_map_t *map_data, const char *track_id,
                          size_t track_id_size, size_t *out) {
    if (map_data == NULL || (track_id == NULL && track_id_size != 0U)) {
        return false;
    }

    for (size_t index = 0U; index < map_data->musics.count; ++index) {
        const mano_music_track_t *track = &map_data->musics.items[index];

        if (mano_text_equals(track->id, track_id, track_id_size)) {
            if (out != NULL) {
                *out = index;
            }

            return true;
        }
    }

    return false;
}

void mano_map_scene_add_adjacent(mano_map_t *map_data, size_t scene_index,
                                 size_t other_index) {
    if (map_data == NULL) {
        return;
    }

    const size_t count = map_data->scenes.count;

    if (scene_index >= count || other_index >= count ||
        scene_index == other_index ||
        mano_scene_is_adjacent(&map_data->scenes.items[scene_index],
                               other_index)) {
        return;
    }

    mano_scene_add_adjacent(&map_data->scenes.items[scene_index], other_index);
    mano_scene_add_adjacent(&map_data->scenes.items[other_index], scene_index);
}

void mano_map_scene_remove_adjacent(mano_map_t *map_data, size_t scene_index,
                                    size_t other_index) {
    if (map_data == NULL) {
        return;
    }

    const size_t count = map_data->scenes.count;

    if (scene_index >= count) {
        return;
    }

    mano_scene_remove_adjacent(&map_data->scenes.items[scene_index],
                               other_index);

    if (other_index < count) {
        mano_scene_remove_adjacent(&map_data->scenes.items[other_index],
                                   scene_index);
    }
}

void mano_map_scene_move_adjacent(mano_map_t *map_data, size_t scene_index,
                                  size_t from, size_t to) {
    if (map_data == NULL || scene_index >= map_data->scenes.count) {
        return;
    }

    mano_scene_move_adjacent(&map_data->scenes.items[scene_index], from, to);
}

bool mano_map_scene_is_adjacent(const mano_map_t *map_data, size_t scene_index,
                                size_t other_index) {
    const mano_scene_t *scene_data =
        mano_map_scene_const_at(map_data, scene_index);

    return scene_data != NULL &&
           mano_scene_is_adjacent(scene_data, other_index);
}

mano_scene_t *mano_map_scene_at(mano_map_t *map_data, size_t index) {
    if (map_data == NULL || index >= map_data->scenes.count) {
        return NULL;
    }

    return &map_data->scenes.items[index];
}

const mano_scene_t *mano_map_scene_const_at(const mano_map_t *map_data,
                                            size_t index) {
    if (map_data == NULL || index >= map_data->scenes.count) {
        return NULL;
    }

    return &map_data->scenes.items[index];
}

mano_music_track_t *mano_map_music_at(mano_map_t *map_data, size_t index) {
    if (map_data == NULL || index >= map_data->musics.count) {
        return NULL;
    }

    return &map_data->musics.items[index];
}

const mano_music_track_t *mano_map_music_const_at(const mano_map_t *map_data,
                                                  size_t index) {
    if (map_data == NULL || index >= map_data->musics.count) {
        return NULL;
    }

    return &map_data->musics.items[index];
}

size_t mano_map_scene_count(const mano_map_t *map_data) {
    return map_data != NULL ? map_data->scenes.count : 0U;
}

size_t mano_map_music_count(const mano_map_t *map_data) {
    return map_data != NULL ? map_data->musics.count : 0U;
}
