#include "manotete/game/data/snapshot_files.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

static bool same_text(const char *left, const char *right) {
    if (left == NULL || left[0] == '\0') {
        return right == NULL || right[0] == '\0';
    }

    return right != NULL && strcmp(left, right) == 0;
}

static bool append_text(char ***items, size_t *count, size_t *capacity,
                        const char *text, size_t text_size) {
    if (text == NULL || text_size == 0U) {
        return true;
    }

    for (size_t index = 0U; index < *count; ++index) {
        if (strlen((*items)[index]) == text_size &&
            memcmp((*items)[index], text, text_size) == 0) {
            return true;
        }
    }

    char *copy = NULL;

    if (mano_text_copy(text, text_size, &copy) != MANO_OK ||
        mano_list_reserve((void **)items, capacity, *count + 1U,
                          sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    (*items)[*count] = copy;
    *count += 1U;
    return true;
}

static char *join_text(const char *left, size_t left_size, const char *right,
                       size_t right_size) {
    char *result = malloc(left_size + right_size + 1U);

    if (result == NULL) {
        return NULL;
    }

    memcpy(result, left, left_size);
    memcpy(result + left_size, right, right_size);
    result[left_size + right_size] = '\0';
    return result;
}

static char *local_character_prefix(const mano_character_t *entry) {
    const size_t id_size = entry->id != NULL ? strlen(entry->id) : 0U;

    return join_text("characters/", sizeof("characters/") - 1U, entry->id,
                     id_size);
}

static char *local_map_prefix(const mano_map_t *entry) {
    const size_t id_size = entry->id != NULL ? strlen(entry->id) : 0U;
    return join_text("maps/", sizeof("maps/") - 1U, entry->id, id_size);
}

static bool rewrite_path(const char *value, const char *from, size_t from_size,
                         const char *to, size_t to_size, char **out) {
    const size_t value_size = value != NULL ? strlen(value) : 0U;
    const mano_path_prefix_pair_t prefixes = {from, from_size, to, to_size};

    const mano_text_result_t result =
        mano_rewrite_path_prefix(value, value_size, prefixes);

    if (result.status != MANO_OK) {
        *out = NULL;
        return false;
    }

    *out = result.text;
    return true;
}

static bool snapshot_character_from(const mano_character_t *local,
                                    const char *prefix, size_t prefix_size,
                                    mano_character_t *out) {
    if (mano_character_clone(local, out) != MANO_OK) {
        return false;
    }

    char *from = local_character_prefix(local);

    if (from == NULL) {
        mano_character_destroy(out);
        return false;
    }

    const mano_path_prefix_pair_t prefixes = {from, strlen(from), prefix,
                                              prefix_size};

    free(from);
    mano_entity_paths_rewrite_character_paths_prefix(out, prefixes);
    return true;
}

static bool snapshot_map_from(const mano_map_t *local, const char *prefix,
                              size_t prefix_size, mano_map_t *out) {
    if (mano_map_clone(local, out) != MANO_OK) {
        return false;
    }

    char *from = local_map_prefix(local);

    if (from == NULL) {
        mano_map_destroy(out);
        return false;
    }

    const mano_path_prefix_pair_t prefixes = {from, strlen(from), prefix,
                                              prefix_size};

    free(from);
    mano_entity_paths_rewrite_map_paths_prefix(out, prefixes);
    return true;
}

static bool same_character(const mano_character_t *left,
                           const mano_character_t *right) {
    mano_json_t *left_json = mano_model_json_character_to_json(left);
    mano_json_t *right_json = mano_model_json_character_to_json(right);

    const mano_text_result_t left_text =
        left_json != NULL ? mano_json_dump(left_json)
                          : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    const mano_text_result_t right_text =
        right_json != NULL ? mano_json_dump(right_json)
                           : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    const bool equal = left_text.status == MANO_OK &&
                       right_text.status == MANO_OK &&
                       strcmp(left_text.text, right_text.text) == 0;

    free(left_text.text);
    free(right_text.text);
    mano_json_destroy(left_json);
    mano_json_destroy(right_json);
    return equal;
}

static bool referenced_ids(const mano_script_document_t *script, char ***items,
                           size_t *count, size_t *capacity) {
    for (size_t index = 0U; index < script->scenes.count; ++index) {
        const mano_script_scene_entry_t *entry = &script->scenes.items[index];

        for (size_t line_index = 0U; line_index < entry->lines.count;
             ++line_index) {
            const mano_script_line_t *line = &entry->lines.items[line_index];

            if (!append_text(items, count, capacity, line->speaker,
                             line->speaker != NULL ? strlen(line->speaker)
                                                   : 0U)) {
                return false;
            }

            for (size_t actor_index = 0U; actor_index < line->actors.count;
                 ++actor_index) {
                const char *id = line->actors.items[actor_index].character_id;

                if (!append_text(items, count, capacity, id,
                                 id != NULL ? strlen(id) : 0U)) {
                    return false;
                }
            }
        }
    }

    return true;
}

mano_text_result_t
mano_snapshot_files_root(const mano_script_document_t *script) {
    if (script == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    const char *id = script->id != NULL ? script->id : "";
    const size_t id_size = strlen(id);
    const char *folder = "/" MANO_SCRIPT_SNAPSHOT_FOLDER;
    char *result = malloc(sizeof("scripts/") + id_size + strlen(folder) + 1U);

    if (result == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(result, "scripts/", sizeof("scripts/") - 1U);
    memcpy(result + sizeof("scripts/") - 1U, id, id_size);

    memcpy(result + sizeof("scripts/") - 1U + id_size, folder,
           strlen(folder) + 1U);

    return (mano_text_result_t){MANO_OK, result};
}

mano_text_result_t
mano_snapshot_files_character_prefix(const mano_script_document_t *script,
                                     const char *id, size_t id_size) {
    const mano_text_result_t root = mano_snapshot_files_root(script);

    if (root.status != MANO_OK) {
        return root;
    }

    const size_t root_size = strlen(root.text);
    const char *suffix = "/" MANO_SNAPSHOT_CHARACTERS_FOLDER "/";
    const size_t suffix_size = strlen(suffix);
    char *result = malloc(root_size + suffix_size + id_size + 2U);

    if (result == NULL) {
        free(root.text);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(result, root.text, root_size);
    memcpy(result + root_size, suffix, suffix_size);
    memcpy(result + root_size + suffix_size, id, id_size);
    result[root_size + suffix_size + id_size] = '/';
    result[root_size + suffix_size + id_size + 1U] = '\0';
    free(root.text);
    return (mano_text_result_t){MANO_OK, result};
}

const mano_character_t *
mano_snapshot_files_find_character_const(const mano_character_list_t *items,
                                         const char *id, size_t id_size) {
    if (items == NULL || id == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        const char *current = items->items[index].id;

        if (current != NULL && strlen(current) == id_size &&
            memcmp(current, id, id_size) == 0) {
            return &items->items[index];
        }
    }

    return NULL;
}

mano_character_t *
mano_snapshot_files_find_character(mano_character_list_t *items, const char *id,
                                   size_t id_size) {
    if (items == NULL || id == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        const char *current = items->items[index].id;

        if (current != NULL && strlen(current) == id_size &&
            memcmp(current, id, id_size) == 0) {
            return &items->items[index];
        }
    }

    return NULL;
}

bool mano_snapshot_files_write_document_file(const char *path, size_t path_size,
                                             const char *text,
                                             size_t text_size) {
    if (path == NULL || path_size == 0U) {
        return false;
    }

    const mano_text_result_t parent = mano_file_parent_path(path, path_size);

    if (parent.status == MANO_OK && parent.text[0] != '\0' &&
        mano_file_io_make_dir(parent.text, strlen(parent.text)) != MANO_OK) {
        free(parent.text);
        return false;
    }

    free(parent.text);

    return mano_file_io_write_text(path, path_size, text != NULL ? text : "",
                                   text_size) == MANO_OK;
}

static void copy_snapshot_file(const mano_store_t *data, const char *from_rel,
                               const char *to_rel) {
    if (from_rel == NULL || from_rel[0] == '\0' || to_rel == NULL ||
        to_rel[0] == '\0' || strcmp(from_rel, to_rel) == 0) {
        return;
    }

    const size_t from_rel_size = strlen(from_rel);
    const size_t to_rel_size = strlen(to_rel);

    const mano_text_result_t from =
        mano_store_path(data, from_rel, from_rel_size);

    const mano_text_result_t to = mano_store_path(data, to_rel, to_rel_size);

    if (from.status != MANO_OK || to.status != MANO_OK) {
        free(from.text);
        free(to.text);
        return;
    }

    uint64_t from_size = 0U;

    if (mano_file_io_size(from.text, strlen(from.text), &from_size) !=
            MANO_OK ||
        from_size == 0U) {
        free(from.text);
        free(to.text);
        return;
    }

    uint64_t to_size = 0U;

    if (mano_file_io_size(to.text, strlen(to.text), &to_size) == MANO_OK &&
        to_size == from_size) {
        free(from.text);
        free(to.text);
        return;
    }

    const mano_text_result_t parent =
        mano_file_parent_path(to.text, strlen(to.text));

    if (parent.status == MANO_OK && parent.text[0] != '\0') {
        (void)mano_file_io_make_dir(parent.text, strlen(parent.text));
    }

    free(parent.text);

    const mano_file_path_pair_t pair = {from.text, strlen(from.text), to.text,
                                        strlen(to.text)};

    (void)mano_file_io_copy(&pair);
    free(from.text);
    free(to.text);
}

static void copy_mapped_files(const mano_store_t *data, const char *from_prefix,
                              const char *to_prefix, size_t to_prefix_size,
                              const char *const *paths, size_t count) {
    for (size_t index = 0U; index < count; ++index) {
        char *destination = NULL;

        if (rewrite_path(paths[index], from_prefix, strlen(from_prefix),
                         to_prefix, to_prefix_size, &destination)) {
            copy_snapshot_file(data, paths[index], destination);
            free(destination);
        }
    }
}

void mano_snapshot_files_copy_character_files(const mano_store_t *data,
                                              const mano_character_t *local,
                                              const char *prefix,
                                              size_t prefix_size) {
    if (data == NULL || local == NULL || prefix == NULL) {
        return;
    }

    char *from = local_character_prefix(local);

    if (from == NULL) {
        return;
    }

    const char *voice[1] = {local->voice};

    copy_mapped_files(data, from, prefix, prefix_size, voice,
                      local->voice != NULL ? 1U : 0U);

    for (size_t index = 0U; index < local->expressions.count; ++index) {
        const char *sprite[1] = {local->expressions.items[index].sprite};
        copy_mapped_files(data, from, prefix, prefix_size, sprite, 1U);
    }

    for (size_t index = 0U; index < local->presets.count; ++index) {
        const char *preset_voice[1] = {local->presets.items[index].voice};
        copy_mapped_files(data, from, prefix, prefix_size, preset_voice, 1U);
    }

    free(from);
}

void mano_snapshot_files_copy_map_files(const mano_store_t *data,
                                        const mano_map_t *local,
                                        const char *prefix,
                                        size_t prefix_size) {
    if (data == NULL || local == NULL || prefix == NULL) {
        return;
    }

    char *from = local_map_prefix(local);

    if (from == NULL) {
        return;
    }

    const char *thumbnail[1] = {local->thumbnail};

    copy_mapped_files(data, from, prefix, prefix_size, thumbnail,
                      local->thumbnail != NULL ? 1U : 0U);

    for (size_t index = 0U; index < local->scenes.count; ++index) {
        const char *image[1] = {local->scenes.items[index].image};
        copy_mapped_files(data, from, prefix, prefix_size, image, 1U);
    }

    for (size_t index = 0U; index < local->musics.count; ++index) {
        const char *rel[1] = {local->musics.items[index].rel};
        copy_mapped_files(data, from, prefix, prefix_size, rel, 1U);
    }

    free(from);
}

static bool merge_character_entry(mano_character_t *captured,
                                  const mano_character_t *local,
                                  const char *prefix, size_t prefix_size) {
    mano_character_t updated = {0};

    if (!snapshot_character_from(local, prefix, prefix_size, &updated)) {
        return false;
    }

    for (size_t index = 0U; index < captured->expressions.count; ++index) {
        const mano_expression_t *old = &captured->expressions.items[index];
        bool kept = false;

        for (size_t other = 0U; other < updated.expressions.count; ++other) {
            if (same_text(updated.expressions.items[other].name, old->name)) {
                kept = true;
                break;
            }
        }

        if (!kept) {
            (void)mano_character_expression_add(
                &updated, old->name, old->name != NULL ? strlen(old->name) : 0U,
                old->sprite, old->sprite != NULL ? strlen(old->sprite) : 0U);
        }
    }

    const bool changed = !same_character(&updated, captured);

    if (changed) {
        mano_character_destroy(captured);
        *captured = updated;
    } else {
        mano_character_destroy(&updated);
    }

    return changed;
}

bool mano_snapshot_files_merge_snapshot_characters(
    mano_script_snapshot_t *merged, const mano_character_list_t *library,
    const mano_script_document_t *script, const char *prefix,
    size_t prefix_size) {
    if (merged == NULL || script == NULL || prefix == NULL) {
        return false;
    }

    char **ids = NULL;
    size_t count = 0U;
    size_t capacity = 0U;
    bool ok = referenced_ids(script, &ids, &count, &capacity);
    bool changed = false;

    for (size_t index = 0U; ok && index < count; ++index) {
        const char *id = ids[index];
        const size_t id_size = strlen(id);

        const mano_character_t *local =
            mano_snapshot_files_find_character_const(library, id, id_size);

        if (local == NULL) {
            continue;
        }

        char *entry_prefix = join_text(prefix, prefix_size, id, id_size);

        char *with_slash =
            entry_prefix != NULL
                ? join_text(entry_prefix, strlen(entry_prefix), "/", 1U)
                : NULL;

        free(entry_prefix);

        if (with_slash == NULL) {
            ok = false;
            break;
        }

        mano_character_t *captured = mano_snapshot_files_find_character(
            &merged->characters, id, id_size);

        if (captured == NULL) {
            mano_character_t added = {0};

            ok = snapshot_character_from(local, with_slash, strlen(with_slash),
                                         &added);

            if (ok && mano_list_reserve((void **)&merged->characters.items,
                                        &merged->characters.capacity,
                                        merged->characters.count + 1U,
                                        sizeof(mano_character_t)) == MANO_OK) {
                merged->characters.items[merged->characters.count] = added;
                merged->characters.count += 1U;
                changed = true;
            } else {
                mano_character_destroy(&added);
                ok = false;
            }
        } else {
            changed = merge_character_entry(captured, local, with_slash,
                                            strlen(with_slash)) ||
                      changed;
        }

        free(with_slash);
    }

    for (size_t index = 0U; index < count; ++index) {
        free(ids[index]);
    }

    free(ids);
    return ok && changed;
}

bool mano_snapshot_files_merge_snapshot_map(
    mano_script_snapshot_t *merged, const mano_script_document_t *script,
    const mano_map_t *local_map, const char *prefix, size_t prefix_size) {
    if (merged == NULL || script == NULL || prefix == NULL) {
        return false;
    }

    if (script->map_id == NULL || script->map_id[0] == '\0') {
        if (!merged->has_bound_map) {
            return false;
        }

        mano_map_destroy(&merged->bound_map);
        merged->has_bound_map = false;
        return true;
    }

    // A fresh binding or a rebound map captures the library map whole; a map
    // the library lost leaves no snapshot behind to freeze stale scenes from.
    if (!merged->has_bound_map ||
        !same_text(merged->bound_map.id, script->map_id)) {
        mano_map_destroy(&merged->bound_map);
        merged->has_bound_map = false;

        if (local_map != NULL) {
            if (!snapshot_map_from(local_map, prefix, prefix_size,
                                   &merged->bound_map)) {
                return false;
            }

            merged->has_bound_map = true;
        }

        return true;
    }

    if (local_map == NULL) {
        return false;
    }

    bool changed = false;

    for (size_t index = 0U; index < local_map->musics.count; ++index) {
        const mano_music_track_t *track = &local_map->musics.items[index];
        bool known = false;

        for (size_t other = 0U; other < merged->bound_map.musics.count;
             ++other) {
            if (same_text(merged->bound_map.musics.items[other].id,
                          track->id)) {
                known = true;
                break;
            }
        }

        if (known) {
            continue;
        }

        char *from = local_map_prefix(local_map);
        char *rel = NULL;

        if (from != NULL &&
            rewrite_path(track->rel, from, strlen(from), prefix, prefix_size,
                         &rel) &&
            rel != NULL) {
            mano_music_track_t added = *track;
            added.rel = rel;

            if (mano_map_music_add(&merged->bound_map, &added) >= 0) {
                changed = true;
            }

            added.rel = NULL;
        }

        free(rel);
        free(from);
    }

    return changed;
}
