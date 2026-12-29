#include "manotete/game/data/script.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_asset_collector.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/store_types.h"
#include "manotete/game/data/text.h"
#include "manotete/game/text/builder.h"

#include "locales_embedded.h"

static void actor_destroy(mano_script_actor_t *item) {
    mano_text_release(&item->character_id);
    mano_text_release(&item->expression);
    item->position = 0;
}

static void actor_list_release(mano_script_actor_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        actor_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_script_actor_list_t){NULL, 0U, 0U};
}

static void line_destroy(mano_script_line_t *item) {
    mano_text_release(&item->text);
    mano_text_release(&item->speaker);
    mano_text_release(&item->spoken_text);
    mano_text_release(&item->voice);
    mano_text_release(&item->music_id);
    actor_list_release(&item->actors);
    item->voice_ready = false;
    item->tone = MANO_TTS_TONE_DEFAULT;
}

static void line_list_release(mano_script_line_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        line_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_script_line_list_t){NULL, 0U, 0U};
}

static void scene_destroy(mano_script_scene_entry_t *item) {
    mano_text_release(&item->name);
    item->has_map_scene = false;
    item->map_scene = 0;
    item->indoor_echo = false;
    line_list_release(&item->lines);
}

static void scene_list_release(mano_script_scene_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        scene_destroy(&list->items[index]);
    }

    free(list->items);
    *list = (mano_script_scene_list_t){NULL, 0U, 0U};
}

void mano_script_snapshot_clear(mano_script_snapshot_t *snapshot) {
    if (snapshot == NULL) {
        return;
    }

    for (size_t index = 0U; index < snapshot->characters.count; ++index) {
        mano_character_destroy(&snapshot->characters.items[index]);
    }

    free(snapshot->characters.items);
    snapshot->characters = (mano_character_list_t){NULL, 0U, 0U};
    mano_map_destroy(&snapshot->bound_map);
    snapshot->has_bound_map = false;
}

void mano_script_document_destroy(mano_script_document_t *script) {
    if (script == NULL) {
        return;
    }

    mano_text_release(&script->id);
    mano_text_release(&script->name);
    mano_text_release(&script->map_id);
    scene_list_release(&script->scenes);
    mano_script_snapshot_clear(&script->snapshot);
    *script = (mano_script_document_t){0};
}

mano_status_t mano_script_document_init(mano_script_document_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = (mano_script_document_t){0};
    return MANO_OK;
}

static mano_status_t actor_clone(const mano_script_actor_t *source,
                                 mano_script_actor_t *out) {
    *out = (mano_script_actor_t){NULL, NULL, source->position};

    mano_status_t status =
        mano_text_clone(source->character_id, &out->character_id);

    if (status == MANO_OK) {
        status = mano_text_clone(source->expression, &out->expression);
    }

    if (status != MANO_OK) {
        actor_destroy(out);
    }

    return status;
}

static mano_status_t line_clone(const mano_script_line_t *source,
                                mano_script_line_t *out) {
    *out = (mano_script_line_t){
        NULL,         NULL, NULL,          NULL, source->voice_ready,
        source->tone, NULL, {NULL, 0U, 0U}};

    mano_status_t status = mano_text_clone(source->text, &out->text);

    if (status == MANO_OK) {
        status = mano_text_clone(source->speaker, &out->speaker);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->spoken_text, &out->spoken_text);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->voice, &out->voice);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->music_id, &out->music_id);
    }

    if (status == MANO_OK) {
        status = mano_list_reserve((void **)&out->actors.items,
                                   &out->actors.capacity, source->actors.count,
                                   sizeof(mano_script_actor_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->actors.count;
         ++index) {
        mano_script_actor_t copy = {NULL, NULL, 0};

        status = actor_clone(&source->actors.items[index], &copy);

        if (status == MANO_OK) {
            out->actors.items[out->actors.count] = copy;
            out->actors.count += 1U;
        }
    }

    if (status != MANO_OK) {
        line_destroy(out);
    }

    return status;
}

static mano_status_t scene_clone(const mano_script_scene_entry_t *source,
                                 mano_script_scene_entry_t *out) {
    *out = (mano_script_scene_entry_t){NULL,
                                       source->has_map_scene,
                                       source->map_scene,
                                       source->indoor_echo,
                                       {NULL, 0U, 0U}};

    mano_status_t status = mano_text_clone(source->name, &out->name);

    if (status == MANO_OK) {
        status =
            mano_list_reserve((void **)&out->lines.items, &out->lines.capacity,
                              source->lines.count, sizeof(mano_script_line_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->lines.count;
         ++index) {
        mano_script_line_t copy = {0};

        status = line_clone(&source->lines.items[index], &copy);

        if (status == MANO_OK) {
            out->lines.items[out->lines.count] = copy;
            out->lines.count += 1U;
        }
    }

    if (status != MANO_OK) {
        scene_destroy(out);
    }

    return status;
}

static mano_status_t snapshot_clone(const mano_script_snapshot_t *source,
                                    mano_script_snapshot_t *out) {
    out->characters = (mano_character_list_t){NULL, 0U, 0U};
    out->has_bound_map = source->has_bound_map;
    mano_status_t status = MANO_OK;

    if (source->has_bound_map) {
        status = mano_map_clone(&source->bound_map, &out->bound_map);

        if (status != MANO_OK) {
            out->has_bound_map = false;
        }
    }

    if (status == MANO_OK) {
        status = mano_list_reserve(
            (void **)&out->characters.items, &out->characters.capacity,
            source->characters.count, sizeof(mano_character_t));
    }

    for (size_t index = 0U;
         status == MANO_OK && index < source->characters.count; ++index) {
        mano_character_t copy = {0};

        status = mano_character_clone(&source->characters.items[index], &copy);

        if (status == MANO_OK) {
            out->characters.items[out->characters.count] = copy;
            out->characters.count += 1U;
        }
    }

    if (status != MANO_OK) {
        mano_script_snapshot_clear(out);
    }

    return status;
}

mano_status_t mano_script_document_clone(const mano_script_document_t *source,
                                         mano_script_document_t *out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    (void)mano_script_document_init(out);
    mano_status_t status = mano_text_clone(source->id, &out->id);

    if (status == MANO_OK) {
        status = mano_text_clone(source->name, &out->name);
    }

    if (status == MANO_OK) {
        status = mano_text_clone(source->map_id, &out->map_id);
    }

    if (status == MANO_OK) {
        status = mano_list_reserve((void **)&out->scenes.items,
                                   &out->scenes.capacity, source->scenes.count,
                                   sizeof(mano_script_scene_entry_t));
    }

    for (size_t index = 0U; status == MANO_OK && index < source->scenes.count;
         ++index) {
        mano_script_scene_entry_t copy = {0};

        status = scene_clone(&source->scenes.items[index], &copy);

        if (status == MANO_OK) {
            out->scenes.items[out->scenes.count] = copy;
            out->scenes.count += 1U;
        }
    }

    if (status == MANO_OK) {
        status = snapshot_clone(&source->snapshot, &out->snapshot);
    }

    if (status != MANO_OK) {
        mano_script_document_destroy(out);
    }

    return status;
}

bool mano_script_scene_echo(const mano_script_scene_entry_t *entry) {
    return entry != NULL && entry->has_map_scene && entry->indoor_echo;
}

bool mano_map_scene_echo(const mano_map_t *bound_map, bool has_map_scene,
                         int map_scene) {
    if (bound_map == NULL || !has_map_scene || map_scene < 0 ||
        (size_t)map_scene >= bound_map->scenes.count) {
        return false;
    }

    return bound_map->scenes.items[map_scene].indoor_echo;
}

int mano_script_document_scene_add(mano_script_document_t *script,
                                   const char *name, size_t name_size,
                                   bool has_map_scene, int map_scene) {
    if (script == NULL ||
        mano_list_reserve((void **)&script->scenes.items,
                          &script->scenes.capacity, script->scenes.count + 1U,
                          sizeof(mano_script_scene_entry_t)) != MANO_OK) {
        return -1;
    }

    mano_script_scene_entry_t added = {
        NULL, has_map_scene, map_scene, false, {NULL, 0U, 0U}};

    if (mano_text_copy(name, name_size, &added.name) != MANO_OK) {
        return -1;
    }

    script->scenes.items[script->scenes.count] = added;
    script->scenes.count += 1U;
    return (int)script->scenes.count - 1;
}

void mano_script_document_scene_remove(mano_script_document_t *script,
                                       size_t index) {
    if (script == NULL || index >= script->scenes.count) {
        return;
    }

    scene_destroy(&script->scenes.items[index]);

    mano_list_remove_at(script->scenes.items, &script->scenes.count, index,
                        sizeof(mano_script_scene_entry_t));
}

void mano_script_document_scene_move(mano_script_document_t *script,
                                     size_t from, size_t to) {
    if (script == NULL || from >= script->scenes.count ||
        to >= script->scenes.count || from == to) {
        return;
    }

    mano_script_scene_entry_t *items = script->scenes.items;
    const mano_script_scene_entry_t moved = items[from];

    if (from < to) {
        memmove(&items[from], &items[from + 1U], (to - from) * sizeof(*items));
    } else {
        memmove(&items[to + 1U], &items[to], (from - to) * sizeof(*items));
    }

    items[to] = moved;
}

int mano_script_document_line_add(mano_script_document_t *script,
                                  size_t scene_index, const char *text,
                                  size_t text_size) {
    if (script == NULL || scene_index >= script->scenes.count) {
        return -1;
    }

    mano_script_line_list_t *lines = &script->scenes.items[scene_index].lines;

    if (mano_list_reserve((void **)&lines->items, &lines->capacity,
                          lines->count + 1U,
                          sizeof(mano_script_line_t)) != MANO_OK) {
        return -1;
    }

    mano_script_line_t added = {0};
    added.tone = MANO_TTS_TONE_DEFAULT;

    if (mano_text_copy(text, text_size, &added.text) != MANO_OK) {
        return -1;
    }

    lines->items[lines->count] = added;
    lines->count += 1U;
    return (int)lines->count - 1;
}

void mano_script_document_line_remove(mano_script_document_t *script,
                                      size_t scene_index, size_t line_index) {
    if (script == NULL || scene_index >= script->scenes.count) {
        return;
    }

    mano_script_line_list_t *lines = &script->scenes.items[scene_index].lines;

    if (line_index >= lines->count) {
        return;
    }

    line_destroy(&lines->items[line_index]);

    mano_list_remove_at(lines->items, &lines->count, line_index,
                        sizeof(mano_script_line_t));
}

void mano_script_document_line_move(mano_script_document_t *script,
                                    size_t scene_index, size_t from,
                                    size_t to) {
    if (script == NULL || scene_index >= script->scenes.count) {
        return;
    }

    mano_script_line_list_t *lines = &script->scenes.items[scene_index].lines;

    if (from >= lines->count || to >= lines->count || from == to) {
        return;
    }

    mano_script_line_t *items = lines->items;
    const mano_script_line_t moved = items[from];

    if (from < to) {
        memmove(&items[from], &items[from + 1U], (to - from) * sizeof(*items));
    } else {
        memmove(&items[to + 1U], &items[to], (from - to) * sizeof(*items));
    }

    items[to] = moved;
}

bool mano_script_name_available(const mano_store_t *data, const char *name,
                                size_t name_size, bool skip,
                                size_t skip_index) {
    const mano_text_result_t candidate = mano_name_folded(name, name_size);

    if (candidate.status != MANO_OK) {
        return false;
    }

    if (candidate.text[0] == '\0') {
        free(candidate.text);
        return false;
    }

    const mano_script_list_t *scripts = mano_store_scripts(data);
    bool available = true;

    if (scripts != NULL) {
        for (size_t index = 0U; index < scripts->count; ++index) {
            if (skip && index == skip_index) {
                continue;
            }

            const mano_text_result_t folded =
                mano_name_folded(scripts->items[index].name,
                                 scripts->items[index].name != NULL
                                     ? strlen(scripts->items[index].name)
                                     : 0U);

            if (folded.status == MANO_OK &&
                strcmp(folded.text, candidate.text) == 0) {
                available = false;
                free(folded.text);
                break;
            }

            free(folded.text);
        }
    }

    free(candidate.text);
    return available;
}

mano_text_result_t mano_script_voice_name(size_t scene_index,
                                          size_t line_index) {
    char buffer[64];

    const int written = snprintf(buffer, sizeof(buffer), "s%03zu_l%03zu.ogg",
                                 scene_index + 1U, line_index + 1U);

    const mano_text_result_t failed = {MANO_ERR_RANGE, NULL};

    if (written <= 0 || (size_t)written >= sizeof(buffer)) {
        return failed;
    }

    char *text = NULL;
    const mano_status_t status = mano_text_copy(buffer, (size_t)written, &text);
    return (mano_text_result_t){status, text};
}

mano_text_result_t
mano_script_scene_name(const mano_script_document_t *script) {
    if (script == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    const mano_locale_t *locale = mano_locale_instance();

    const char *label =
        locale != NULL
            ? mano_locale_tr(locale, mano_i18n_embedded_key_scriptSceneLabel,
                             strlen(mano_i18n_embedded_key_scriptSceneLabel))
            : NULL;

    const size_t label_size = label != NULL ? strlen(label) : 0U;
    char number[32];

    const int number_length =
        snprintf(number, sizeof(number), " %zu", script->scenes.count + 1U);

    if (number_length <= 0 || (size_t)number_length >= sizeof(number)) {
        return (mano_text_result_t){MANO_ERR_RANGE, NULL};
    }

    mano_text_builder_t builder;
    mano_text_builder_init(&builder);
    mano_status_t status = MANO_OK;

    if (label != NULL) {
        status = mano_text_builder_append(&builder, label, label_size);
    }

    if (status == MANO_OK) {
        status =
            mano_text_builder_append(&builder, number, (size_t)number_length);
    }

    if (status != MANO_OK) {
        mano_text_builder_release(&builder);
        return (mano_text_result_t){status, NULL};
    }

    return mano_text_builder_finish(&builder);
}

void mano_asset_list_destroy(mano_asset_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    *list = (mano_asset_list_t){NULL, 0U, 0U};
}

mano_status_t mano_script_assets(const mano_script_document_t *script,
                                 const mano_store_t *data,
                                 mano_asset_list_t *out) {
    if (script == NULL || data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_script_asset_collector_collect(script, data, out);
}
