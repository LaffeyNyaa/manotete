#include "manotete/game/script/package_json_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

void mano_package_json_reader_read_line(const mano_json_t *line_item,
                                        mano_script_document_t *result,
                                        int scene_index,
                                        mano_script_scene_entry_t *entry) {
    if (line_item == NULL || result == NULL || entry == NULL ||
        scene_index < 0) {
        return;
    }

    char *text = NULL;

    if (!mano_json_fields_read_string(line_item, "text", 4U, &text)) {
        return;
    }

    const int line_index = mano_script_document_line_add(
        result, (size_t)scene_index, text != NULL ? text : "",
        text != NULL ? strlen(text) : 0U);

    free(text);

    if (line_index < 0 || (size_t)line_index >= entry->lines.count) {
        return;
    }

    mano_script_line_t *line = &entry->lines.items[(size_t)line_index];
    (void)mano_script_json_line_from_json(line_item, line);
    (void)mano_script_json_actors_from_json(line_item, &line->actors);
}

void mano_package_json_reader_read_scenes(const mano_json_t *scenes,
                                          mano_script_document_t *result) {
    if (scenes == NULL || scenes->kind != MANO_JSON_ARRAY || result == NULL) {
        return;
    }

    const char *default_name = mano_locale_tr(
        mano_locale_instance(), mano_i18n_embedded_key_labelScene,
        strlen(mano_i18n_embedded_key_labelScene));

    for (const mano_json_t *scene_item = scenes->child; scene_item != NULL;
         scene_item = scene_item->next) {
        if (scene_item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        char *scene_name = NULL;

        if (default_name != NULL &&
            mano_text_assign(&scene_name, default_name, strlen(default_name)) !=
                MANO_OK) {
            continue;
        }

        if (!mano_json_fields_read_string(scene_item, "name", 4U,
                                          &scene_name)) {
            free(scene_name);
            continue;
        }

        bool has_map_scene = false;
        int map_scene = 0;

        (void)mano_script_json_map_scene_from_json(scene_item, &has_map_scene,
                                                   &map_scene);

        const int scene_index = mano_script_document_scene_add(
            result, scene_name != NULL ? scene_name : "",
            scene_name != NULL ? strlen(scene_name) : 0U, has_map_scene,
            map_scene);

        free(scene_name);

        if (scene_index < 0 || (size_t)scene_index >= result->scenes.count) {
            continue;
        }

        mano_script_scene_entry_t *entry =
            &result->scenes.items[(size_t)scene_index];

        bool indoor_echo = false;

        if (mano_script_json_indoor_echo_from_json(scene_item, &indoor_echo)) {
            entry->indoor_echo = indoor_echo;
        }

        const mano_json_t *lines = mano_json_get(scene_item, "lines", 5U);

        if (lines == NULL || lines->kind != MANO_JSON_ARRAY) {
            continue;
        }

        for (const mano_json_t *line_item = lines->child; line_item != NULL;
             line_item = line_item->next) {
            if (line_item->kind == MANO_JSON_OBJECT) {
                mano_package_json_reader_read_line(line_item, result,
                                                   scene_index, entry);
            }
        }
    }
}
