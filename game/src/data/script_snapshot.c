#include "manotete/game/data/script_snapshot.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/snapshot_files.h"
#include "manotete/game/data/storage_json.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

#define MANO_JSON_FIELD(key) key, sizeof(key) - 1U

static bool same_text(const char *left, const char *right) {
    if (left == NULL || left[0] == '\0') {
        return right == NULL || right[0] == '\0';
    }

    return right != NULL && strcmp(left, right) == 0;
}

typedef struct snapshot_name_list {
    char **items;
    size_t count;
    size_t capacity;
} snapshot_name_list_t;

static bool collect_entry_name(const char *name, size_t name_size,
                               bool is_directory, void *user) {
    (void)is_directory;
    snapshot_name_list_t *names = user;
    char *copy = NULL;

    if (mano_text_copy(name, name_size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&names->items, &names->capacity,
                          names->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    names->items[names->count] = copy;
    names->count += 1U;
    return true;
}

static const mano_map_t *find_map(const mano_map_list_t *items,
                                  const char *id) {
    if (items == NULL || id == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        if (same_text(items->items[index].id, id)) {
            return &items->items[index];
        }
    }

    return NULL;
}

static bool clone_snapshot(const mano_script_snapshot_t *source,
                           mano_script_snapshot_t *out) {
    mano_script_snapshot_t copy = {0};
    bool ok = true;

    for (size_t index = 0U; index < source->characters.count; ++index) {
        mano_character_t cloned = {0};

        if (mano_character_clone(&source->characters.items[index], &cloned) !=
                MANO_OK ||
            mano_list_reserve((void **)&copy.characters.items,
                              &copy.characters.capacity,
                              copy.characters.count + 1U,
                              sizeof(mano_character_t)) != MANO_OK) {
            mano_character_destroy(&cloned);
            ok = false;
            break;
        }

        copy.characters.items[copy.characters.count] = cloned;
        copy.characters.count += 1U;
    }

    if (ok && source->has_bound_map) {
        ok = mano_map_clone(&source->bound_map, &copy.bound_map) == MANO_OK;
        copy.has_bound_map = ok;
    }

    if (!ok) {
        mano_script_snapshot_clear(&copy);
        return false;
    }

    mano_script_snapshot_clear(out);
    *out = copy;
    return true;
}

static char *join3(const char *first, size_t first_size, const char *second,
                   size_t second_size, const char *third, size_t third_size) {
    char *result = malloc(first_size + second_size + third_size + 1U);

    if (result == NULL) {
        return NULL;
    }

    memcpy(result, first, first_size);
    memcpy(result + first_size, second, second_size);
    memcpy(result + first_size + second_size, third, third_size);
    result[first_size + second_size + third_size] = '\0';
    return result;
}

bool mano_script_snapshot_has_character(const mano_script_document_t *script,
                                        const char *id, size_t id_size) {
    if (script == NULL || id == NULL) {
        return false;
    }

    return mano_snapshot_files_find_character_const(
               &script->snapshot.characters, id, id_size) != NULL;
}

bool mano_script_snapshot_rename_character_folder(
    const mano_store_t *data, const char *script_id, size_t script_id_size,
    const mano_id_pair_t *rename) {
    if (data == NULL || script_id == NULL || rename == NULL) {
        return false;
    }

    const char *prefix = "scripts/";

    const char *middle =
        "/" MANO_SCRIPT_SNAPSHOT_FOLDER "/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/";

    const char *old_id = rename->from;
    const char *new_id = rename->to;
    const size_t old_size = old_id != NULL ? strlen(old_id) : 0U;
    const size_t new_size = new_id != NULL ? strlen(new_id) : 0U;
    const size_t prefix_size = sizeof(prefix) - 1U;
    const size_t middle_size = strlen(middle);
    const size_t base_size = prefix_size + script_id_size + middle_size;
    char *base = malloc(base_size + 1U);

    if (base == NULL) {
        return false;
    }

    memcpy(base, prefix, prefix_size);
    memcpy(base + prefix_size, script_id, script_id_size);
    memcpy(base + prefix_size + script_id_size, middle, middle_size);
    base[base_size] = '\0';

    char *from_rel = join3(base, base_size, old_id, old_size, "", 0U);
    char *to_rel = join3(base, base_size, new_id, new_size, "", 0U);
    free(base);

    if (from_rel == NULL || to_rel == NULL) {
        free(from_rel);
        free(to_rel);
        return false;
    }

    const mano_text_result_t from =
        mano_store_path(data, from_rel, strlen(from_rel));

    const mano_text_result_t to = mano_store_path(data, to_rel, strlen(to_rel));
    free(from_rel);
    free(to_rel);

    if (from.status != MANO_OK || to.status != MANO_OK) {
        free(from.text);
        free(to.text);
        return false;
    }

    bool is_directory = false;

    if (mano_file_io_is_directory(from.text, strlen(from.text),
                                  &is_directory) != MANO_OK ||
        !is_directory) {
        free(from.text);
        free(to.text);
        return true;
    }

    const bool moved = mano_rename_directory(from.text, strlen(from.text),
                                             to.text, strlen(to.text));

    free(from.text);
    free(to.text);
    return moved;
}

void mano_script_snapshot_load(const mano_store_t *data,
                               mano_script_document_t *script) {
    if (data == NULL || script == NULL) {
        return;
    }

    mano_script_snapshot_clear(&script->snapshot);
    const mano_text_result_t root = mano_snapshot_files_root(script);

    if (root.status != MANO_OK) {
        return;
    }

    const size_t root_size = strlen(root.text);

    if (script->map_id != NULL && script->map_id[0] != '\0') {
        const mano_text_result_t folder =
            mano_file_join(root.text, root_size, MANO_SNAPSHOT_MAP_FOLDER,
                           sizeof(MANO_SNAPSHOT_MAP_FOLDER) - 1U);

        if (folder.status == MANO_OK) {
            mano_json_t *document = NULL;

            if (mano_storage_json_read_document(
                    folder.text, strlen(folder.text), "map.json",
                    sizeof("map.json") - 1U, &document) == MANO_OK) {
                mano_map_t captured = {0};

                if (mano_storage_json_map_from_json(document, script->map_id,
                                                    strlen(script->map_id),
                                                    &captured) == MANO_OK) {
                    script->snapshot.bound_map = captured;
                    script->snapshot.has_bound_map = true;
                } else {
                    mano_map_destroy(&captured);
                }
            }

            mano_json_destroy(document);
            free(folder.text);
        }
    }

    const mano_text_result_t characters_dir =
        mano_file_join(root.text, root_size, MANO_SNAPSHOT_CHARACTERS_FOLDER,
                       sizeof(MANO_SNAPSHOT_CHARACTERS_FOLDER) - 1U);

    free(root.text);

    if (characters_dir.status != MANO_OK) {
        return;
    }

    snapshot_name_list_t names = {NULL, 0U, 0U};

    (void)mano_file_io_entries(characters_dir.text, strlen(characters_dir.text),
                               "", 0U, MANO_FILE_ENTRY_FILTER_DIRECTORIES,
                               collect_entry_name, &names);

    for (size_t index = 0U; index < names.count; ++index) {
        char *entry = names.items[index];
        const size_t entry_size = strlen(entry);

        const mano_text_result_t folder =
            mano_file_join(characters_dir.text, strlen(characters_dir.text),
                           entry, entry_size);

        if (folder.status != MANO_OK) {
            continue;
        }

        mano_json_t *document = NULL;

        if (mano_storage_json_read_document(
                folder.text, strlen(folder.text), "character.json",
                sizeof("character.json") - 1U, &document) == MANO_OK) {
            mano_character_t captured = {0};

            if (mano_storage_json_character_from_json(
                    document, entry, entry_size, &captured) == MANO_OK &&
                mano_list_reserve((void **)&script->snapshot.characters.items,
                                  &script->snapshot.characters.capacity,
                                  script->snapshot.characters.count + 1U,
                                  sizeof(mano_character_t)) == MANO_OK) {
                script->snapshot.characters
                    .items[script->snapshot.characters.count] = captured;

                script->snapshot.characters.count += 1U;
            } else {
                mano_character_destroy(&captured);
            }
        }

        mano_json_destroy(document);
        free(folder.text);
        free(entry);
    }

    free(names.items);
    free(characters_dir.text);
}

bool mano_script_snapshot_sync(mano_store_t *data,
                               mano_script_document_t *script) {
    if (data == NULL || script == NULL) {
        return false;
    }

    mano_script_snapshot_t merged = {0};

    if (!clone_snapshot(&script->snapshot, &merged)) {
        return false;
    }

    const mano_text_result_t root = mano_snapshot_files_root(script);

    if (root.status != MANO_OK) {
        mano_script_snapshot_clear(&merged);
        return false;
    }

    const size_t root_size = strlen(root.text);

    char *character_prefix =
        join3(root.text, root_size, "/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/",
              sizeof("/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/") - 1U, "", 0U);

    char *map_prefix =
        join3(root.text, root_size, "/" MANO_SNAPSHOT_MAP_FOLDER "/",
              sizeof("/" MANO_SNAPSHOT_MAP_FOLDER "/") - 1U, "", 0U);

    free(root.text);

    if (character_prefix == NULL || map_prefix == NULL) {
        free(character_prefix);
        free(map_prefix);
        mano_script_snapshot_clear(&merged);
        return false;
    }

    const mano_map_t *local_map =
        script->map_id != NULL && script->map_id[0] != '\0'
            ? find_map(mano_store_maps(data), script->map_id)
            : NULL;

    // Both merges run unconditionally: a short-circuit here would leave a
    // fresh map binding uncaptured just because the cast also changed.
    const bool characters_changed =
        mano_snapshot_files_merge_snapshot_characters(
            &merged, mano_store_characters(data), script, character_prefix,
            strlen(character_prefix));

    const bool map_changed = mano_snapshot_files_merge_snapshot_map(
        &merged, script, local_map, map_prefix, strlen(map_prefix));

    const bool changed = characters_changed || map_changed;

    if (!changed) {
        free(character_prefix);
        free(map_prefix);
        mano_script_snapshot_clear(&merged);
        return false;
    }

    mano_script_snapshot_clear(&script->snapshot);
    script->snapshot = merged;

    for (size_t index = 0U; index < script->snapshot.characters.count;
         ++index) {
        const mano_character_t *captured =
            &script->snapshot.characters.items[index];

        const char *id = captured->id != NULL ? captured->id : "";
        const size_t id_size = strlen(id);

        const mano_character_t *local =
            mano_snapshot_files_find_character_const(
                mano_store_characters(data), id, id_size);

        if (local != NULL) {
            char *prefix = join3(character_prefix, strlen(character_prefix), id,
                                 id_size, "/", 1U);

            if (prefix != NULL) {
                mano_snapshot_files_copy_character_files(data, local, prefix,
                                                         strlen(prefix));

                free(prefix);
            }
        }
    }

    if (local_map != NULL && script->snapshot.has_bound_map) {
        mano_snapshot_files_copy_map_files(data, local_map, map_prefix,
                                           strlen(map_prefix));
    }

    free(character_prefix);
    free(map_prefix);
    return mano_script_snapshot_write(data, script);
}

bool mano_script_snapshot_write(const mano_store_t *data,
                                const mano_script_document_t *script) {
    if (data == NULL || script == NULL) {
        return false;
    }

    const mano_text_result_t root = mano_snapshot_files_root(script);

    if (root.status != MANO_OK) {
        return false;
    }

    const size_t root_size = strlen(root.text);
    bool written = true;

    for (size_t index = 0U; index < script->snapshot.characters.count;
         ++index) {
        const mano_character_t *captured =
            &script->snapshot.characters.items[index];

        const char *id = captured->id != NULL ? captured->id : "";

        char *rel =
            join3(root.text, root_size, "/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/",
                  sizeof("/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/") - 1U, "", 0U);

        char *path = rel != NULL ? join3(rel, strlen(rel), id, strlen(id),
                                         "/character.json",
                                         sizeof("/character.json") - 1U)
                                 : NULL;

        free(rel);

        const mano_json_t *json = mano_model_json_character_to_json(captured);

        const mano_text_result_t text =
            json != NULL ? mano_json_dump(json)
                         : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

        if (path != NULL) {
            const mano_text_result_t full =
                mano_store_path(data, path, strlen(path));

            if (full.status == MANO_OK &&
                !mano_snapshot_files_write_document_file(
                    full.text, strlen(full.text), text.text,
                    text.text != NULL ? strlen(text.text) : 0U)) {
                written = false;
            }

            free(full.text);
        } else {
            written = false;
        }

        free(path);
        free(text.text);
        mano_json_destroy((mano_json_t *)json);
    }

    if (script->map_id == NULL || script->map_id[0] == '\0') {
        // The document no longer binds a map, so a leftover captured map.json
        // would resurrect it on the next load.
        char *rel = join3(
            root.text, root_size, "/" MANO_SNAPSHOT_MAP_FOLDER "/map.json",
            sizeof("/" MANO_SNAPSHOT_MAP_FOLDER "/map.json") - 1U, "", 0U);

        if (rel != NULL) {
            const mano_text_result_t full =
                mano_store_path(data, rel, strlen(rel));

            if (full.status == MANO_OK) {
                (void)mano_file_io_remove(full.text, strlen(full.text));
            }

            free(full.text);
            free(rel);
        }

        free(root.text);
        return written;
    }

    if (script->snapshot.has_bound_map) {
        char *rel = join3(
            root.text, root_size, "/" MANO_SNAPSHOT_MAP_FOLDER "/map.json",
            sizeof("/" MANO_SNAPSHOT_MAP_FOLDER "/map.json") - 1U, "", 0U);

        const mano_json_t *json =
            mano_storage_json_map_document_to_json(&script->snapshot.bound_map);

        const mano_text_result_t text =
            json != NULL ? mano_json_dump(json)
                         : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

        if (rel != NULL) {
            const mano_text_result_t full =
                mano_store_path(data, rel, strlen(rel));

            if (full.status == MANO_OK &&
                !mano_snapshot_files_write_document_file(
                    full.text, strlen(full.text), text.text,
                    text.text != NULL ? strlen(text.text) : 0U)) {
                written = false;
            }

            free(full.text);
        } else {
            written = false;
        }

        free(rel);
        free(text.text);
        mano_json_destroy((mano_json_t *)json);
    }

    free(root.text);
    return written;
}

void mano_script_snapshot_rename_character(mano_script_document_t *script,
                                           const mano_id_pair_t *rename) {
    if (script == NULL || rename == NULL) {
        return;
    }

    const char *old_id = rename->from;
    const char *new_id = rename->to;

    mano_character_t *captured = mano_snapshot_files_find_character(
        &script->snapshot.characters, old_id,
        old_id != NULL ? strlen(old_id) : 0U);

    if (captured == NULL) {
        return;
    }

    const mano_text_result_t from = mano_snapshot_files_character_prefix(
        script, old_id, old_id != NULL ? strlen(old_id) : 0U);

    const mano_text_result_t to = mano_snapshot_files_character_prefix(
        script, new_id, new_id != NULL ? strlen(new_id) : 0U);

    if (from.status == MANO_OK && to.status == MANO_OK) {
        const mano_path_prefix_pair_t prefixes = {from.text, strlen(from.text),
                                                  to.text, strlen(to.text)};

        mano_entity_paths_rewrite_character_paths_prefix(captured, prefixes);
    }

    free(from.text);
    free(to.text);

    (void)mano_text_assign(&captured->id, new_id,
                           new_id != NULL ? strlen(new_id) : 0U);
}

void mano_script_snapshot_rename_map(mano_script_document_t *script,
                                     const mano_id_pair_t *rename) {
    if (script == NULL || rename == NULL) {
        return;
    }

    if (script->snapshot.has_bound_map &&
        same_text(script->snapshot.bound_map.id, rename->from)) {
        (void)mano_text_assign(&script->snapshot.bound_map.id, rename->to,
                               rename->to != NULL ? strlen(rename->to) : 0U);
    }
}

bool mano_script_snapshot_rewrite_character_json(
    mano_json_t *root, const char *id, size_t id_size,
    mano_path_prefix_pair_t prefixes) {
    if (root == NULL) {
        return false;
    }

    mano_character_t captured = {0};

    if (mano_storage_json_character_from_json(root, id, id_size, &captured) !=
        MANO_OK) {
        return false;
    }

    mano_entity_paths_rewrite_character_paths_prefix(&captured, prefixes);
    mano_json_t *replacement = mano_model_json_character_to_json(&captured);
    mano_character_destroy(&captured);

    if (replacement == NULL) {
        return false;
    }

    // Replace the root's contents in place so the caller keeps the same node.
    *root = *replacement;
    *replacement = (mano_json_t){0};
    mano_json_destroy(replacement);
    return true;
}

bool mano_script_snapshot_rewrite_map_json(mano_json_t *root,
                                           mano_path_prefix_pair_t prefixes) {
    if (root == NULL) {
        return false;
    }

    char *stored_id = NULL;
    (void)mano_json_fields_text_or(root, MANO_JSON_FIELD("id"), &stored_id);

    mano_map_t captured = {0};

    if (mano_storage_json_map_from_json(
            root, stored_id, stored_id != NULL ? strlen(stored_id) : 0U,
            &captured) != MANO_OK) {
        free(stored_id);
        return false;
    }

    free(stored_id);
    mano_entity_paths_rewrite_map_paths_prefix(&captured, prefixes);

    mano_json_t *replacement =
        mano_storage_json_map_document_to_json(&captured);

    mano_map_destroy(&captured);

    if (replacement == NULL) {
        return false;
    }

    *root = *replacement;
    *replacement = (mano_json_t){0};
    mano_json_destroy(replacement);
    return true;
}
