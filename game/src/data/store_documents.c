#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/migration.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/stale_temp_sweep.h"
#include "manotete/game/data/storage.h"
#include "manotete/game/data/storage_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"

#include "locales_embedded.h"

#define MANO_LIBRARY_TRASH_NAME ".trash"
#define MANO_LIBRARY_SWEEP_DEPTH 3U

struct mano_store {
    char *user_dir;
    mano_character_list_t characters;
    mano_map_list_t maps;
    mano_script_list_t scripts;
    mano_startup_renames_t load_renames;
};

static bool write_json_document(const char *path, size_t path_size,
                                const mano_json_t *root) {
    const mano_text_result_t text = mano_json_dump(root);

    if (text.status != MANO_OK) {
        return false;
    }

    const mano_status_t status = mano_file_io_write_atomic_text(
        path, path_size, text.text, strlen(text.text));

    free(text.text);
    return status == MANO_OK;
}

bool mano_store_character_save(const mano_store_t *store,
                               const mano_character_t *character) {
    if (store == NULL || character == NULL) {
        return false;
    }

    const mano_json_t *root = mano_model_json_character_to_json(character);
    const mano_text_result_t dir = mano_store_character_dir(store, character);

    if (root == NULL || dir.status != MANO_OK) {
        mano_json_destroy((mano_json_t *)root);
        free(dir.text);
        return false;
    }

    const mano_text_result_t path =
        mano_file_join(dir.text, strlen(dir.text), "character.json",
                       sizeof("character.json") - 1U);

    free(dir.text);

    if (path.status != MANO_OK) {
        mano_json_destroy((mano_json_t *)root);
        return false;
    }

    const bool ok = write_json_document(path.text, strlen(path.text), root);
    free(path.text);
    mano_json_destroy((mano_json_t *)root);
    return ok;
}

bool mano_store_map_save(const mano_store_t *store,
                         const mano_map_t *map_data) {
    if (store == NULL || map_data == NULL) {
        return false;
    }

    const mano_json_t *root = mano_storage_json_map_document_to_json(map_data);
    const mano_text_result_t dir = mano_store_map_dir(store, map_data);

    if (root == NULL || dir.status != MANO_OK) {
        mano_json_destroy((mano_json_t *)root);
        free(dir.text);
        return false;
    }

    const mano_text_result_t path = mano_file_join(
        dir.text, strlen(dir.text), "map.json", sizeof("map.json") - 1U);

    free(dir.text);

    if (path.status != MANO_OK) {
        mano_json_destroy((mano_json_t *)root);
        return false;
    }

    const bool ok = write_json_document(path.text, strlen(path.text), root);
    free(path.text);
    mano_json_destroy((mano_json_t *)root);
    return ok;
}

static void restore_scripts(mano_store_t *store,
                            const mano_script_list_t *scripts,
                            const size_t *affected, size_t affected_count) {
    (void)mano_store_scripts_replace(store, scripts);

    for (size_t index = 0U; index < affected_count; ++index) {
        (void)mano_store_script_save(store, affected[index]);
    }
}

bool mano_store_map_delete(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->maps.count) {
        return false;
    }

    const char *map_id = store->maps.items[index].id;

    const mano_script_list_t backup = {
        store->scripts.items, store->scripts.count, store->scripts.capacity};

    size_t *affected = calloc(
        store->scripts.count != 0U ? store->scripts.count : 1U, sizeof(size_t));

    size_t affected_count = 0U;

    if (affected == NULL) {
        return false;
    }

    mano_script_list_t cloned = {NULL, 0U, 0U};

    if (mano_list_reserve((void **)&cloned.items, &cloned.capacity,
                          backup.count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        free(affected);
        return false;
    }

    for (size_t script_index = 0U; script_index < backup.count;
         ++script_index) {
        if (mano_script_document_clone(&backup.items[script_index],
                                       &cloned.items[cloned.count]) !=
            MANO_OK) {
            mano_store_clear_scripts(&cloned);
            free(affected);
            return false;
        }

        cloned.count += 1U;
    }

    for (size_t script_index = 0U; script_index < store->scripts.count;
         ++script_index) {
        mano_script_document_t *script = &store->scripts.items[script_index];

        if (script->map_id == NULL || map_id == NULL ||
            strcmp(script->map_id, map_id) != 0) {
            continue;
        }

        mano_text_release(&script->map_id);

        for (size_t scene_index = 0U; scene_index < script->scenes.count;
             ++scene_index) {
            script->scenes.items[scene_index].has_map_scene = false;
            script->scenes.items[scene_index].map_scene = 0;
            script->scenes.items[scene_index].indoor_echo = false;
        }

        affected[affected_count] = script_index;
        affected_count += 1U;
    }

    bool saved = true;

    for (size_t index_saved = 0U; index_saved < affected_count; ++index_saved) {
        saved = mano_store_script_save(store, affected[index_saved]) && saved;
    }

    const size_t id_size = map_id != NULL ? strlen(map_id) : 0U;
    char *relative = malloc(sizeof("maps/") + id_size + 1U);

    if (relative == NULL) {
        saved = false;
    } else {
        memcpy(relative, "maps/", sizeof("maps/") - 1U);
        memcpy(relative + sizeof("maps/") - 1U, map_id, id_size);
        relative[sizeof("maps/") - 1U + id_size] = '\0';

        if (!mano_store_discard_folder(store, relative,
                                       sizeof("maps/") + id_size - 1U)) {
            saved = false;
        }

        free(relative);
    }

    if (!saved) {
        restore_scripts(store, &cloned, affected, affected_count);
        mano_store_clear_scripts(&cloned);
        free(affected);
        return false;
    }

    mano_store_clear_scripts(&cloned);
    free(affected);
    mano_map_destroy(&store->maps.items[index]);

    mano_list_remove_at(store->maps.items, &store->maps.count, index,
                        sizeof(mano_map_t));

    return true;
}

bool mano_store_map_scene_remove(mano_store_t *store,
                                 mano_map_scene_ref_t ref) {
    if (store == NULL || ref.map >= store->maps.count) {
        return false;
    }

    mano_map_t *target = &store->maps.items[ref.map];

    if (ref.scene >= target->scenes.count) {
        return false;
    }

    const mano_map_t original_clone = *target;
    // A shallow copy of the map would alias owned lists; clone fully for
    // rollback before touching it.
    mano_map_t original = {0};

    if (mano_map_clone(&original_clone, &original) != MANO_OK) {
        return false;
    }

    const char *map_id = target->id;

    const mano_script_list_t backup = {
        store->scripts.items, store->scripts.count, store->scripts.capacity};

    mano_script_list_t cloned = {NULL, 0U, 0U};

    size_t *affected = calloc(
        store->scripts.count != 0U ? store->scripts.count : 1U, sizeof(size_t));

    size_t affected_count = 0U;

    if (affected == NULL ||
        mano_list_reserve((void **)&cloned.items, &cloned.capacity,
                          backup.count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        mano_map_destroy(&original);
        free(affected);
        return false;
    }

    for (size_t script_index = 0U; script_index < backup.count;
         ++script_index) {
        if (mano_script_document_clone(&backup.items[script_index],
                                       &cloned.items[cloned.count]) !=
            MANO_OK) {
            mano_store_clear_scripts(&cloned);
            mano_map_destroy(&original);
            free(affected);
            return false;
        }

        cloned.count += 1U;
    }

    mano_map_scene_remove(target, ref.scene);
    const int removed = (int)ref.scene;

    for (size_t script_index = 0U; script_index < store->scripts.count;
         ++script_index) {
        mano_script_document_t *script = &store->scripts.items[script_index];

        if (script->map_id == NULL || map_id == NULL ||
            strcmp(script->map_id, map_id) != 0) {
            continue;
        }

        bool changed = false;

        for (size_t scene_index = 0U; scene_index < script->scenes.count;
             ++scene_index) {
            mano_script_scene_entry_t *entry =
                &script->scenes.items[scene_index];

            if (!entry->has_map_scene) {
                continue;
            }

            if (entry->map_scene == removed) {
                entry->has_map_scene = false;
                entry->map_scene = 0;
                entry->indoor_echo = false;
                changed = true;
            } else if (entry->map_scene > removed) {
                --entry->map_scene;
                changed = true;
            }
        }

        if (changed) {
            affected[affected_count] = script_index;
            affected_count += 1U;
        }
    }

    bool saved = mano_store_map_save(store, target);

    for (size_t index_saved = 0U; index_saved < affected_count; ++index_saved) {
        saved = mano_store_script_save(store, affected[index_saved]) && saved;
    }

    if (!saved) {
        mano_map_destroy(&store->maps.items[ref.map]);
        store->maps.items[ref.map] = original;
        original = (mano_map_t){0};
        (void)mano_store_map_save(store, &store->maps.items[ref.map]);
        restore_scripts(store, &cloned, affected, affected_count);
    }

    mano_store_clear_scripts(&cloned);
    mano_map_destroy(&original);
    free(affected);
    return saved;
}

bool mano_store_map_scene_echo_changed(mano_store_t *store,
                                       mano_map_scene_ref_t ref,
                                       bool indoor_echo) {
    if (store == NULL || ref.map >= store->maps.count) {
        return false;
    }

    const char *map_id = store->maps.items[ref.map].id;

    const mano_script_list_t backup = {
        store->scripts.items, store->scripts.count, store->scripts.capacity};

    mano_script_list_t cloned = {NULL, 0U, 0U};

    size_t *affected = calloc(
        store->scripts.count != 0U ? store->scripts.count : 1U, sizeof(size_t));

    size_t affected_count = 0U;

    if (affected == NULL ||
        mano_list_reserve((void **)&cloned.items, &cloned.capacity,
                          backup.count,
                          sizeof(mano_script_document_t)) != MANO_OK) {
        free(affected);
        return false;
    }

    for (size_t script_index = 0U; script_index < backup.count;
         ++script_index) {
        if (mano_script_document_clone(&backup.items[script_index],
                                       &cloned.items[cloned.count]) !=
            MANO_OK) {
            mano_store_clear_scripts(&cloned);
            free(affected);
            return false;
        }

        cloned.count += 1U;
    }

    for (size_t script_index = 0U; script_index < store->scripts.count;
         ++script_index) {
        mano_script_document_t *script = &store->scripts.items[script_index];

        if (script->map_id == NULL || map_id == NULL ||
            strcmp(script->map_id, map_id) != 0) {
            continue;
        }

        bool changed = false;

        for (size_t scene_index = 0U; scene_index < script->scenes.count;
             ++scene_index) {
            mano_script_scene_entry_t *entry =
                &script->scenes.items[scene_index];

            if (entry->has_map_scene && entry->map_scene == (int)ref.scene &&
                entry->indoor_echo != indoor_echo) {
                entry->indoor_echo = indoor_echo;
                changed = true;
            }
        }

        if (changed) {
            affected[affected_count] = script_index;
            affected_count += 1U;
        }
    }

    bool saved = true;

    for (size_t index_saved = 0U; index_saved < affected_count; ++index_saved) {
        saved = mano_store_script_save(store, affected[index_saved]) && saved;
    }

    if (!saved) {
        restore_scripts(store, &cloned, affected, affected_count);
    }

    mano_store_clear_scripts(&cloned);
    free(affected);
    return saved;
}

static bool set_json_string(mano_json_t *object, const char *key,
                            const char *text) {
    const size_t size = text != NULL ? strlen(text) : 0U;

    mano_json_t *child =
        mano_json_create_string(text != NULL ? text : "", size);

    if (child == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool set_json_number(mano_json_t *object, const char *key,
                            double value) {
    mano_json_t *child = mano_json_create_number(value);

    if (child == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool set_json_bool(mano_json_t *object, const char *key, bool value) {
    mano_json_t *child = mano_json_create_bool(value);

    if (child == NULL ||
        mano_json_set(object, key, strlen(key), child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

static bool push_json_child(mano_json_t *array, mano_json_t *child) {
    if (child == NULL || mano_json_array_push(array, child) != MANO_OK) {
        mano_json_destroy(child);
        return false;
    }

    return true;
}

bool mano_store_script_save_document(const mano_store_t *store,
                                     const mano_script_document_t *script) {
    if (store == NULL || script == NULL) {
        return false;
    }

    mano_json_t *root = mano_json_create_object();
    mano_json_t *scenes = mano_json_create_array();

    if (root == NULL || scenes == NULL) {
        mano_json_destroy(root);
        mano_json_destroy(scenes);
        return false;
    }

    bool ok = set_json_string(root, "id", script->id) &&
              set_json_string(root, "name", script->name) &&
              set_json_string(root, "map_id", script->map_id);

    for (size_t scene_index = 0U; ok && scene_index < script->scenes.count;
         ++scene_index) {
        const mano_script_scene_entry_t *entry =
            &script->scenes.items[scene_index];

        mano_json_t *item = mano_json_create_object();
        mano_json_t *lines = mano_json_create_array();

        if (item == NULL || lines == NULL) {
            mano_json_destroy(item);
            mano_json_destroy(lines);
            ok = false;
            break;
        }

        ok = set_json_string(item, "name", entry->name) &&
             set_json_number(item, "map_scene",
                             (double)(entry->has_map_scene
                                          ? entry->map_scene
                                          : MANO_NO_MAP_SCENE_VALUE)) &&
             set_json_bool(item, "indoor_echo", entry->indoor_echo);

        for (size_t line_index = 0U; ok && line_index < entry->lines.count;
             ++line_index) {
            const mano_script_line_t *line = &entry->lines.items[line_index];
            mano_json_t *line_item = mano_script_json_line_to_json(line);
            mano_json_t *actors = mano_script_json_line_actors_to_json(line);

            if (line_item == NULL || actors == NULL ||
                mano_json_set(line_item, "actors", sizeof("actors") - 1U,
                              actors) != MANO_OK) {
                mano_json_destroy(line_item);
                mano_json_destroy(actors);
                ok = false;
                break;
            }

            ok = push_json_child(lines, line_item);
        }

        if (ok) {
            ok = mano_json_set(item, "lines", sizeof("lines") - 1U, lines) ==
                 MANO_OK;

            if (ok) {
                lines = NULL;
            }
        }

        mano_json_destroy(lines);

        if (ok) {
            ok = push_json_child(scenes, item);
        } else {
            mano_json_destroy(item);
        }
    }

    if (ok) {
        ok = mano_json_set(root, "scenes", sizeof("scenes") - 1U, scenes) ==
             MANO_OK;

        if (ok) {
            scenes = NULL;
        }
    }

    mano_json_destroy(scenes);

    if (!ok) {
        mano_json_destroy(root);
        return false;
    }

    const mano_text_result_t dir = mano_store_script_dir(store, script);

    if (dir.status != MANO_OK) {
        mano_json_destroy(root);
        return false;
    }

    (void)mano_file_io_make_dir(dir.text, strlen(dir.text));

    const mano_text_result_t path = mano_file_join(
        dir.text, strlen(dir.text), "script.json", sizeof("script.json") - 1U);

    free(dir.text);

    if (path.status != MANO_OK) {
        mano_json_destroy(root);
        return false;
    }

    const bool written =
        write_json_document(path.text, strlen(path.text), root);

    free(path.text);
    mano_json_destroy(root);
    return written;
}

bool mano_store_script_save(mano_store_t *store, size_t index) {
    if (store == NULL || index >= store->scripts.count) {
        return false;
    }

    (void)mano_script_snapshot_sync(store, &store->scripts.items[index]);
    return mano_store_script_save_document(store, &store->scripts.items[index]);
}
