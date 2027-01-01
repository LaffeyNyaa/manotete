#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/script/package_json_reader.h"
#include "manotete/game/script/package_parts.h"

#include "locales_embedded.h"

static bool mano_pkg_json_put(const mano_json_t *object, const char *key,
                              const mano_json_t *child) {
    if (child == NULL) {
        return false;
    }

    // Ownership stays with the caller on failure, matching mano_json_set.
    return mano_json_set(object, key, strlen(key), child) == MANO_OK;
}

static bool mano_pkg_json_put_text(const mano_json_t *object, const char *key,
                                   const char *value) {
    return mano_pkg_json_put(
        object, key,
        mano_json_create_string(value != NULL ? value : "",
                                value != NULL ? strlen(value) : 0U));
}

static bool mano_pkg_json_put_int(const mano_json_t *object, const char *key,
                                  double value) {
    return mano_pkg_json_put(object, key, mano_json_create_number(value));
}

static bool mano_pkg_json_put_bool(const mano_json_t *object, const char *key,
                                   bool value) {
    return mano_pkg_json_put(object, key, mano_json_create_bool(value));
}

static bool mano_pkg_json_append(const mano_json_t *array,
                                 const mano_json_t *child) {
    if (child == NULL) {
        return false;
    }

    // Ownership stays with the caller on failure, matching
    // mano_json_array_push.
    return mano_json_array_push(array, child) == MANO_OK;
}

mano_json_t *
mano_script_package_script_to_json(const mano_script_document_t *script) {
    if (script == NULL) {
        return NULL;
    }

    mano_json_t *root = mano_json_create_object();
    mano_json_t *scenes = mano_json_create_array();

    if (root == NULL || scenes == NULL ||
        !mano_pkg_json_put_text(root, "id", script->id) ||
        !mano_pkg_json_put_text(root, "name", script->name) ||
        !mano_pkg_json_put_text(root, "map_id", script->map_id)) {
        mano_json_destroy(scenes);
        mano_json_destroy(root);
        return NULL;
    }

    for (size_t index = 0; index < script->scenes.count; ++index) {
        const mano_script_scene_entry_t *entry = &script->scenes.items[index];
        mano_json_t *scene_item = mano_json_create_object();
        mano_json_t *lines = mano_json_create_array();

        const double map_scene = entry->has_map_scene
                                     ? (double)entry->map_scene
                                     : (double)MANO_NO_MAP_SCENE_VALUE;

        if (scene_item == NULL || lines == NULL ||
            !mano_pkg_json_put_text(scene_item, "name", entry->name) ||
            !mano_pkg_json_put_int(scene_item, "map_scene", map_scene) ||
            !mano_pkg_json_put_bool(scene_item, "indoor_echo",
                                    entry->indoor_echo)) {
            mano_json_destroy(lines);
            mano_json_destroy(scene_item);
            mano_json_destroy(scenes);
            mano_json_destroy(root);
            return NULL;
        }

        for (size_t line_index = 0; line_index < entry->lines.count;
             ++line_index) {
            const mano_script_line_t *line = &entry->lines.items[line_index];
            mano_json_t *line_item = mano_script_json_line_to_json(line);
            mano_json_t *actors = mano_script_json_line_actors_to_json(line);

            if (line_item == NULL || actors == NULL ||
                !mano_pkg_json_put(line_item, "actors", actors) ||
                !mano_pkg_json_append(lines, line_item)) {
                mano_json_destroy(actors);
                mano_json_destroy(line_item);
                mano_json_destroy(lines);
                mano_json_destroy(scene_item);
                mano_json_destroy(scenes);
                mano_json_destroy(root);
                return NULL;
            }
        }

        if (!mano_pkg_json_put(scene_item, "lines", lines) ||
            !mano_pkg_json_append(scenes, scene_item)) {
            mano_json_destroy(scene_item);
            mano_json_destroy(scenes);
            mano_json_destroy(root);
            return NULL;
        }
    }

    if (!mano_pkg_json_put(root, "scenes", scenes)) {
        mano_json_destroy(root);
        return NULL;
    }

    return root;
}

mano_json_t *mano_script_package_map_to_json(const mano_map_t *map_data) {
    mano_json_t *root = mano_json_create_object();
    mano_json_t *scenes = mano_json_create_array();
    mano_json_t *musics = mano_json_create_array();

    if (root == NULL || scenes == NULL || musics == NULL) {
        mano_json_destroy(musics);
        mano_json_destroy(scenes);
        mano_json_destroy(root);
        return NULL;
    }

    if (map_data != NULL) {
        const double spawn_scene = map_data->has_spawn_scene
                                       ? (double)map_data->spawn_scene
                                       : (double)MANO_NO_SPAWN_SCENE_VALUE;

        if (!mano_pkg_json_put_text(root, "id", map_data->id) ||
            !mano_pkg_json_put_text(root, "name", map_data->name) ||
            !mano_pkg_json_put_text(root, "thumbnail", map_data->thumbnail) ||
            !mano_pkg_json_put_text(root, "background", map_data->background) ||
            !mano_pkg_json_put_int(root, "spawn_scene", spawn_scene)) {
            mano_json_destroy(musics);
            mano_json_destroy(scenes);
            mano_json_destroy(root);
            return NULL;
        }

        for (size_t index = 0; index < map_data->scenes.count; ++index) {
            if (!mano_pkg_json_append(scenes,
                                      mano_model_json_scene_to_json(
                                          &map_data->scenes.items[index]))) {
                mano_json_destroy(musics);
                mano_json_destroy(scenes);
                mano_json_destroy(root);
                return NULL;
            }
        }

        for (size_t index = 0; index < map_data->musics.count; ++index) {
            if (!mano_pkg_json_append(musics,
                                      mano_model_json_music_to_json(
                                          &map_data->musics.items[index]))) {
                mano_json_destroy(musics);
                mano_json_destroy(scenes);
                mano_json_destroy(root);
                return NULL;
            }
        }
    }

    if (!mano_pkg_json_put(root, "scenes", scenes) ||
        !mano_pkg_json_put(root, "musics", musics)) {
        mano_json_destroy(root);
        return NULL;
    }

    return root;
}

const mano_map_t *mano_script_package_find_map(const mano_store_t *data,
                                               const char *id, size_t id_size) {
    if (data == NULL || id == NULL) {
        return NULL;
    }

    const mano_map_list_t *maps = mano_store_maps(data);

    for (size_t index = 0; index < maps->count; ++index) {
        if (mano_text_equals(maps->items[index].id, id, id_size)) {
            return &maps->items[index];
        }
    }

    return NULL;
}

bool mano_script_package_document_from_json(const mano_json_t *root,
                                            mano_script_document_t *out) {
    if (root == NULL || root->kind != MANO_JSON_OBJECT || out == NULL) {
        return false;
    }

    mano_script_document_t result;

    if (mano_script_document_init(&result) != MANO_OK) {
        return false;
    }

    const char *default_name =
        mano_locale_tr(mano_locale_instance(), mano_i18n_embedded_key_scriptNew,
                       strlen(mano_i18n_embedded_key_scriptNew));

    if (default_name != NULL &&
        mano_text_assign(&result.name, default_name, strlen(default_name)) !=
            MANO_OK) {
        mano_script_document_destroy(&result);
        return false;
    }

    if (!mano_json_fields_read_string(root, "id", 2U, &result.id) ||
        !mano_json_fields_read_string(root, "name", 4U, &result.name) ||
        !mano_json_fields_read_string(root, "map_id", 6U, &result.map_id)) {
        mano_script_document_destroy(&result);
        return false;
    }

    const mano_json_t *scenes = mano_json_get(root, "scenes", 6U);

    if (scenes != NULL && scenes->kind == MANO_JSON_ARRAY) {
        mano_package_json_reader_read_scenes(scenes, &result);
    }

    mano_script_document_destroy(out);
    *out = result;

    return true;
}
