#include "manotete/game/data/scene_entry_parser.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/scene.h"

#include "locales_embedded.h"

void mano_scene_entry_parser_parse(const mano_json_t *item,
                                   const mano_map_t *map_data,
                                   mano_scene_adjacency_edge_list_t *edges) {
    if (item == NULL || item->kind != MANO_JSON_OBJECT || map_data == NULL ||
        edges == NULL) {
        return;
    }

    const mano_json_t *scene_name =
        mano_json_get(item, "name", sizeof("name") - 1U);

    const char *fallback = NULL;

    if (scene_name == NULL || scene_name->kind != MANO_JSON_STRING) {
        const mano_locale_t *locale = mano_locale_instance();

        if (locale != NULL) {
            fallback =
                mano_locale_tr(locale, mano_i18n_embedded_key_labelScene,
                               strlen(mano_i18n_embedded_key_labelScene));
        }
    }

    const mano_scene_placement_t placement = {{0.0F, 0.0F, 0.0F}, 0.0F};

    const int scene_index = mano_map_scene_add(
        map_data,
        scene_name != NULL && scene_name->kind == MANO_JSON_STRING
            ? scene_name->text
            : fallback,
        scene_name != NULL && scene_name->kind == MANO_JSON_STRING
            ? scene_name->text_size
            : (fallback != NULL ? strlen(fallback) : 0U),
        placement);

    if (scene_index < 0) {
        return;
    }

    const size_t index = (size_t)scene_index;
    mano_scene_t *scene_data = mano_map_scene_at(map_data, index);

    if (scene_data == NULL) {
        return;
    }

    (void)mano_json_fields_read_string(item, "image", sizeof("image") - 1U,
                                       &scene_data->image);

    const mano_json_t *position =
        mano_json_get(item, "position", sizeof("position") - 1U);

    if (position != NULL && position->kind == MANO_JSON_ARRAY) {
        size_t axis = 0U;

        for (const mano_json_t *value = position->child;
             value != NULL && axis < 3U; value = value->next, ++axis) {
            scene_data->position[axis] = value->kind == MANO_JSON_NUMBER
                                             ? (float)value->value.number
                                             : 0.0F;
        }
    }

    (void)mano_json_fields_read_number(item, "yaw", sizeof("yaw") - 1U,
                                       &scene_data->yaw);

    (void)mano_json_fields_read_boolean(item, "indoor_echo",
                                        sizeof("indoor_echo") - 1U,
                                        &scene_data->indoor_echo);

    (void)mano_json_fields_read_string(
        item, "music_id", sizeof("music_id") - 1U, &scene_data->music_id);

    const mano_json_t *adjacent =
        mano_json_get(item, "adjacent", sizeof("adjacent") - 1U);

    if (adjacent == NULL || adjacent->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *value = adjacent->child; value != NULL;
         value = value->next) {
        if (value->kind != MANO_JSON_NUMBER) {
            continue;
        }

        int64_t whole = 0;

        if (!mano_json_fields_whole(value, &whole) || whole < 0 ||
            whole == (int64_t)scene_index) {
            continue;
        }

        if (mano_list_reserve((void **)&edges->items, &edges->capacity,
                              edges->count + 1U,
                              sizeof(mano_scene_adjacency_edge_t)) != MANO_OK) {
            return;
        }

        edges->items[edges->count].scene_index = index;

        edges->items[edges->count].other_index =
            mano_json_fields_clamped_int(value);

        edges->count += 1U;
    }
}
