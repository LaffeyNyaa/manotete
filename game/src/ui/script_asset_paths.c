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

            const mano_character_t *character =
                mano_script_editor_host_character_by_id(
                    mano_game_script_ui(game), entry->character_id,
                    strlen(entry->character_id));

            if (character == NULL || character->expressions.count == 0) {
                continue;
            }

            const char *sprite = character->expressions.items[0].sprite;

            for (size_t expr = 0; expr < character->expressions.count; ++expr) {
                if (strcmp(character->expressions.items[expr].name,
                           entry->expression) == 0) {
                    sprite = character->expressions.items[expr].sprite;
                    break;
                }
            }

            mano_script_asset_paths_append(game, paths, sprite);
        }
    }
}

void mano_script_asset_paths_append_scene(mano_game_t *game,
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
    if (paths->count < 2) {
        return;
    }

    for (size_t i = 1; i < paths->count; ++i) {
        size_t j = i;

        while (j > 0 && strcmp(paths->items[j - 1], paths->items[i]) > 0) {
            char *swap = paths->items[j - 1];
            paths->items[j - 1] = paths->items[j];
            paths->items[j] = swap;
            --j;
        }
    }

    size_t unique = 1;

    for (size_t i = 1; i < paths->count; ++i) {
        if (strcmp(paths->items[i], paths->items[unique - 1]) != 0) {
            paths->items[unique++] = paths->items[i];
        }
    }

    for (size_t i = unique; i < paths->count; ++i) {
        free(paths->items[i]);
    }

    paths->count = unique;
}
