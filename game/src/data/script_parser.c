#include "manotete/game/data/script_parser.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/storage_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static const char *localized(const char *key) {
    const mano_locale_t *locale = mano_locale_instance();
    return locale != NULL ? mano_locale_tr(locale, key, strlen(key)) : NULL;
}

static const mano_map_t *find_echo_map(const mano_script_document_t *script,
                                       const mano_store_t *data) {
    if (script->snapshot.has_bound_map) {
        return &script->snapshot.bound_map;
    }

    if (script->map_id == NULL || script->map_id[0] == '\0') {
        return NULL;
    }

    const mano_map_list_t *maps = mano_store_maps(data);

    if (maps == NULL) {
        return NULL;
    }

    const size_t id_size = strlen(script->map_id);

    for (size_t index = 0U; index < maps->count; ++index) {
        const char *current = maps->items[index].id;

        if (current != NULL && strlen(current) == id_size &&
            memcmp(current, script->map_id, id_size) == 0) {
            return &maps->items[index];
        }
    }

    return NULL;
}

static void parse_script_line(const mano_json_t *line_item,
                              mano_script_document_t *script,
                              size_t scene_index) {
    if (line_item == NULL || line_item->kind != MANO_JSON_OBJECT) {
        return;
    }

    char *text = NULL;

    if (!mano_json_fields_read_string(line_item, MANO_JSON_FIELD("text"),
                                      &text)) {
        return;
    }

    const int line_index = mano_script_document_line_add(
        script, scene_index, text, text != NULL ? strlen(text) : 0U);

    free(text);

    if (line_index < 0 || scene_index >= script->scenes.count ||
        (size_t)line_index >= script->scenes.items[scene_index].lines.count) {
        return;
    }

    mano_script_line_t *line =
        &script->scenes.items[scene_index].lines.items[line_index];

    const bool parsed =
        mano_script_json_line_from_json(line_item, line) == MANO_OK &&
        mano_script_json_actors_from_json(line_item, &line->actors) == MANO_OK;

    if (!parsed) {
        mano_script_document_line_remove(script, scene_index,
                                         (size_t)line_index);
    }
}

static void parse_script_scene(const mano_json_t *scene_item,
                               mano_script_document_t *script,
                               const mano_map_t *echo_map, bool *legacy_echo) {
    if (scene_item == NULL || scene_item->kind != MANO_JSON_OBJECT) {
        return;
    }

    const char *fallback = localized(mano_i18n_embedded_key_labelScene);
    char *scene_name = NULL;

    if (mano_json_fields_read_string(scene_item, MANO_JSON_FIELD("name"),
                                     &scene_name) &&
        scene_name != NULL) {
        // Use the stored name when present; NULL keeps the localized fallback.
    } else {
        free(scene_name);
        scene_name = NULL;
    }

    bool has_map_scene = false;
    int map_scene = 0;

    if (!mano_script_json_map_scene_from_json(scene_item, &has_map_scene,
                                              &map_scene)) {
        has_map_scene = false;
        map_scene = 0;
    }

    const int scene_index = mano_script_document_scene_add(
        script, scene_name != NULL ? scene_name : fallback,
        scene_name != NULL ? strlen(scene_name)
                           : (fallback != NULL ? strlen(fallback) : 0U),
        has_map_scene, map_scene);

    free(scene_name);

    if (scene_index < 0 || (size_t)scene_index >= script->scenes.count) {
        return;
    }

    mano_script_scene_entry_t *entry = &script->scenes.items[scene_index];
    bool stored_echo = false;

    if (!mano_script_json_indoor_echo_from_json(scene_item, &stored_echo)) {
        *legacy_echo = true;

        stored_echo = mano_map_scene_echo(echo_map, entry->has_map_scene,
                                          entry->map_scene);
    }

    entry->indoor_echo = stored_echo;

    const mano_json_t *lines =
        mano_json_get(scene_item, MANO_JSON_FIELD("lines"));

    if (lines == NULL || lines->kind != MANO_JSON_ARRAY) {
        return;
    }

    for (const mano_json_t *line_item = lines->child; line_item != NULL;
         line_item = line_item->next) {
        parse_script_line(line_item, script, (size_t)scene_index);
    }
}

bool mano_script_parser_parse_script(mano_store_t *data, const char *directory,
                                     size_t directory_size, const char *name,
                                     size_t name_size) {
    if (data == NULL || directory == NULL || name == NULL) {
        return false;
    }

    mano_json_t *root = NULL;

    if (mano_storage_json_read_document(
            directory, directory_size, "script.json",
            sizeof("script.json") - 1U, &root) != MANO_OK) {
        return false;
    }

    const char *fallback = localized(mano_i18n_embedded_key_scriptNew);
    char *stored_id = NULL;
    char *stored_name = NULL;
    char *map_id = NULL;

    (void)mano_json_fields_read_string(root, MANO_JSON_FIELD("id"), &stored_id);

    (void)mano_json_fields_read_string(root, MANO_JSON_FIELD("name"),
                                       &stored_name);

    (void)mano_json_fields_read_string(root, MANO_JSON_FIELD("map_id"),
                                       &map_id);

    mano_script_document_t script = {0};
    (void)mano_script_document_init(&script);
    (void)mano_text_copy(name, name_size, &script.id);

    if (stored_name != NULL) {
        free(script.name);
        script.name = stored_name;
        stored_name = NULL;
    } else {
        free(stored_name);
        stored_name = NULL;

        (void)mano_text_copy(fallback, fallback != NULL ? strlen(fallback) : 0U,
                             &script.name);
    }

    free(script.map_id);
    script.map_id = map_id;
    map_id = NULL;

    mano_script_snapshot_load(data, &script);
    const mano_map_t *echo_map = find_echo_map(&script, data);
    bool legacy_echo = false;
    const mano_json_t *scenes = mano_json_get(root, MANO_JSON_FIELD("scenes"));

    if (scenes != NULL && scenes->kind == MANO_JSON_ARRAY) {
        for (const mano_json_t *scene_item = scenes->child; scene_item != NULL;
             scene_item = scene_item->next) {
            parse_script_scene(scene_item, &script, echo_map, &legacy_echo);
        }
    }

    const bool id_changed =
        stored_id != NULL && (strlen(stored_id) != name_size ||
                              memcmp(stored_id, name, name_size) != 0);

    if ((legacy_echo || id_changed) && stored_id != NULL) {
        const mano_id_pair_t rename = {stored_id, script.id};

        mano_entity_paths_rewrite_script_voice_paths(&script, &rename);
        (void)mano_script_snapshot_write(data, &script);
        (void)mano_store_script_save_document(data, &script);
    }

    free(stored_id);
    mano_json_destroy(root);

    mano_script_list_t *scripts = mano_store_scripts_mut(data);

    if (scripts == NULL ||
        mano_list_reserve((void **)&scripts->items, &scripts->capacity,
                          scripts->count + 1U,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        mano_script_document_destroy(&script);
        return false;
    }

    scripts->items[scripts->count] = script;
    scripts->count += 1U;
    return true;
}
