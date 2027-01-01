#include "manotete/game/ui/script_asset_paths.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/script_editor_host.h"

void mano_script_asset_paths_append(mano_game_t *game, mano_text_list_t *paths,
                                    const char *relative) {
    if (relative == NULL || relative[0] == '\0') {
        return;
    }

    mano_text_result_t absolute = mano_game_absolute_path(game, relative);

    if (absolute.status == MANO_OK && absolute.text != NULL) {
        mano_text_list_push(paths, absolute.text, strlen(absolute.text));
    }

    free(absolute.text);
}

void mano_script_asset_paths_append_sprites(
    mano_game_t *game, const mano_script_scene_entry_t *scene,
    mano_text_list_t *paths) {
    if (scene == NULL) {
        return;
    }

    for (size_t line = 0; line < scene->lines.count; ++line) {
        const mano_script_line_t *current = &scene->lines.items[line];

        for (size_t actor = 0; actor < current->actors.count; ++actor) {
            const mano_script_actor_t *entry = &current->actors.items[actor];

            if (entry->character_id == NULL) {
                continue;
            }

            const mano_character_t *character =
                mano_script_editor_host_character_by_id(
                    mano_game_script_ui(game), entry->character_id,
                    strlen(entry->character_id));

            if (character == NULL || character->expressions.count == 0) {
                continue;
            }

            const char *sprite = character->expressions.items[0].sprite;

            for (size_t expr = 0; expr < character->expressions.count; ++expr) {
                if (entry->expression != NULL &&
                    character->expressions.items[expr].name != NULL &&
                    strcmp(character->expressions.items[expr].name,
                           entry->expression) == 0) {
                    sprite = character->expressions.items[expr].sprite;
                    break;
                }
            }

            mano_script_asset_paths_append(game, paths, sprite);
        }
    }
}

void mano_script_asset_paths_append_scene(const mano_game_t *game,
                                          const mano_script_document_t *script,
                                          const mano_map_t *map, size_t index,
                                          mano_text_list_t *paths) {
    if (script == NULL || index >= script->scenes.count) {
        return;
    }

    const mano_script_scene_entry_t *scene = &script->scenes.items[index];

    if (map != NULL && scene->has_map_scene && scene->map_scene >= 0 &&
        (size_t)scene->map_scene < map->scenes.count) {
        mano_script_asset_paths_append(
            game, paths, map->scenes.items[(size_t)scene->map_scene].image);
    }

    mano_script_asset_paths_append_sprites(game, scene, paths);
}

void mano_script_asset_paths_dedupe(mano_text_list_t *paths) {
    if (paths == NULL || paths->count < 2) {
        return;
    }

    for (size_t i = 1; i < paths->count; ++i) {
        char *key = paths->items[i];
        size_t j = i;

        while (j > 0 && strcmp(paths->items[j - 1], key) > 0) {
            paths->items[j] = paths->items[j - 1];
            --j;
        }

        paths->items[j] = key;
    }

    size_t unique = 0;

    for (size_t i = 0; i < paths->count; ++i) {
        if (unique > 0 &&
            strcmp(paths->items[i], paths->items[unique - 1]) == 0) {
            free(paths->items[i]);
            continue;
        }

        paths->items[unique++] = paths->items[i];
    }

    // The slots past `unique` still alias kept or freed entries; zero them so
    // a later release never frees a path twice.
    for (size_t i = unique; i < paths->count; ++i) {
        paths->items[i] = NULL;
    }

    paths->count = unique;
}
