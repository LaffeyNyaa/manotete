#include "manotete/game/data/script_asset_collector.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"

static bool same_text(const char *left, const char *right) {
    if (left == NULL || left[0] == '\0') {
        return right == NULL || right[0] == '\0';
    }

    return right != NULL && strcmp(left, right) == 0;
}

static const mano_map_t *find_map(const mano_store_t *data, const char *id) {
    const mano_map_list_t *maps = mano_store_maps(data);

    if (maps == NULL || id == NULL) {
        return NULL;
    }

    const size_t id_size = strlen(id);

    for (size_t index = 0U; index < maps->count; ++index) {
        const char *current = maps->items[index].id;

        if (current != NULL && strlen(current) == id_size &&
            memcmp(current, id, id_size) == 0) {
            return &maps->items[index];
        }
    }

    return NULL;
}

static const mano_character_t *find_character(const mano_store_t *data,
                                              const char *id) {
    const mano_character_list_t *characters = mano_store_characters(data);

    if (characters == NULL || id == NULL) {
        return NULL;
    }

    const size_t id_size = strlen(id);

    for (size_t index = 0U; index < characters->count; ++index) {
        const char *current = characters->items[index].id;

        if (current != NULL && strlen(current) == id_size &&
            memcmp(current, id, id_size) == 0) {
            return &characters->items[index];
        }
    }

    return NULL;
}

static const char *find_expression(const mano_character_t *owner,
                                   const char *wanted) {
    if (owner == NULL || wanted == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < owner->expressions.count; ++index) {
        const mano_expression_t *item = &owner->expressions.items[index];

        if (same_text(item->name, wanted) || same_text(item->sprite, wanted)) {
            return item->sprite;
        }
    }

    return NULL;
}

static bool add_asset(mano_asset_list_t *target, const char *relative) {
    if (relative == NULL || relative[0] == '\0') {
        return true;
    }

    const size_t size = strlen(relative);

    for (size_t index = 0U; index < target->count; ++index) {
        if (strlen(target->items[index]) == size &&
            memcmp(target->items[index], relative, size) == 0) {
            return true;
        }
    }

    char *copy = NULL;

    if (mano_text_copy(relative, size, &copy) != MANO_OK ||
        mano_list_reserve((void **)&target->items, &target->capacity,
                          target->count + 1U, sizeof(char *)) != MANO_OK) {
        free(copy);
        return false;
    }

    target->items[target->count] = copy;
    target->count += 1U;
    return true;
}

static bool collect_actor_assets(const mano_script_line_t *line,
                                 const mano_store_t *data,
                                 mano_asset_list_t *target) {
    for (size_t index = 0U; index < line->actors.count; ++index) {
        const mano_script_actor_t *actor = &line->actors.items[index];

        const mano_character_t *owner =
            find_character(data, actor->character_id);

        if (owner == NULL) {
            continue;
        }

        const char *sprite = find_expression(owner, actor->expression);

        if (sprite != NULL && !add_asset(target, sprite)) {
            return false;
        }
    }

    return true;
}

static bool collect_line_assets(const mano_script_line_t *line,
                                const mano_map_t *bound_map,
                                const mano_store_t *data,
                                mano_asset_list_t *target) {
    if (bound_map != NULL && line->music_id != NULL &&
        line->music_id[0] != '\0') {
        size_t music = 0U;

        if (mano_map_music_index(bound_map, line->music_id,
                                 strlen(line->music_id), &music) &&
            music < bound_map->musics.count &&
            !add_asset(target, bound_map->musics.items[music].rel)) {
            return false;
        }
    }

    if (!collect_actor_assets(line, data, target)) {
        return false;
    }

    if (line->voice_ready && !add_asset(target, line->voice)) {
        return false;
    }

    return true;
}

mano_status_t
mano_script_asset_collector_collect(const mano_script_document_t *script,
                                    const mano_store_t *data,
                                    mano_asset_list_t *out) {
    if (script == NULL || data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_asset_list_t collected = {NULL, 0U, 0U};
    const mano_map_t *bound_map = find_map(data, script->map_id);
    mano_status_t status = MANO_OK;

    for (size_t index = 0U; index < script->scenes.count; ++index) {
        const mano_script_scene_entry_t *entry = &script->scenes.items[index];

        if (bound_map != NULL && entry->has_map_scene &&
            entry->map_scene >= 0 &&
            (size_t)entry->map_scene < bound_map->scenes.count &&
            !add_asset(&collected,
                       bound_map->scenes.items[entry->map_scene].image)) {
            status = MANO_ERR_ALLOC;
            break;
        }

        for (size_t line_index = 0U; line_index < entry->lines.count;
             ++line_index) {
            if (!collect_line_assets(&entry->lines.items[line_index], bound_map,
                                     data, &collected)) {
                status = MANO_ERR_ALLOC;
                break;
            }
        }

        if (status != MANO_OK) {
            break;
        }
    }

    if (status != MANO_OK) {
        mano_asset_list_destroy(&collected);
        return status;
    }

    mano_asset_list_destroy(out);
    *out = collected;
    return MANO_OK;
}
