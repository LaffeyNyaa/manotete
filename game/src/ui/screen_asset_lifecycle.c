#include "manotete/game/ui/screen_asset_lifecycle.h"

#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"

void mano_screen_asset_lifecycle_append_texture(const mano_text_list_t *paths,
                                                const char *relative,
                                                size_t relative_size) {
    if (relative == NULL || relative_size == 0U) {
        return;
    }

    (void)mano_text_list_push(paths, relative, relative_size);
}

mano_text_list_t
mano_screen_asset_lifecycle_screen_textures(const mano_game_t *game,
                                            mano_screen_t target) {
    mano_text_list_t paths;
    mano_text_list_init(&paths);
    const mano_store_t *data = mano_game_data(game);

    switch (target) {
    case MANO_SCREEN_NEW_GAME:
    case MANO_SCREEN_MAP_LIST:
        if (data != NULL) {
            const mano_map_list_t *maps = mano_store_maps(data);

            for (size_t index = 0U; index < maps->count; ++index) {
                const char *thumbnail = maps->items[index].thumbnail;

                if (thumbnail != NULL) {
                    mano_screen_asset_lifecycle_append_texture(
                        &paths, thumbnail, strlen(thumbnail));
                }
            }
        }

        break;

    case MANO_SCREEN_CHARACTER_LIST:
        if (data != NULL) {
            const mano_character_list_t *characters =
                mano_store_characters(data);

            for (size_t index = 0U; index < characters->count; ++index) {
                const mano_expression_list_t *expressions =
                    &characters->items[index].expressions;

                if (expressions->count > 0U &&
                    expressions->items[0].sprite != NULL) {
                    const char *sprite = expressions->items[0].sprite;

                    mano_screen_asset_lifecycle_append_texture(&paths, sprite,
                                                               strlen(sprite));
                }
            }
        }

        break;

    case MANO_SCREEN_CHARACTER_EDIT: {
        const mano_character_t *entry = mano_game_current_character(game);

        if (entry != NULL) {
            for (size_t index = 0U; index < entry->expressions.count; ++index) {
                const char *sprite = entry->expressions.items[index].sprite;

                if (sprite != NULL) {
                    mano_screen_asset_lifecycle_append_texture(&paths, sprite,
                                                               strlen(sprite));
                }
            }
        }

        break;
    }

    case MANO_SCREEN_MAP_EDIT: {
        const mano_map_t *map_data = mano_game_current_map(game);

        if (map_data != NULL) {
            if (map_data->thumbnail != NULL) {
                mano_screen_asset_lifecycle_append_texture(
                    &paths, map_data->thumbnail, strlen(map_data->thumbnail));
            }

            for (size_t index = 0U; index < map_data->scenes.count; ++index) {
                const char *image = map_data->scenes.items[index].image;

                if (image != NULL) {
                    mano_screen_asset_lifecycle_append_texture(&paths, image,
                                                               strlen(image));
                }
            }
        }

        break;
    }

    case MANO_SCREEN_SCENE_EDIT: {
        const mano_scene_t *scene = mano_game_current_scene(game);

        if (scene != NULL && scene->image != NULL) {
            mano_screen_asset_lifecycle_append_texture(&paths, scene->image,
                                                       strlen(scene->image));
        }

        break;
    }

    default:
        break;
    }

    return paths;
}

void mano_screen_asset_lifecycle_reset_screen_view(const mano_game_t *game,
                                                   mano_screen_t from) {
    if (from == MANO_SCREEN_NEW_GAME) {
        mano_lobby_form_t *lobby = mano_game_lobby(game);

        if (lobby != NULL) {
            mano_lobby_state_t *state = mano_lobby_form_state(lobby);

            if (state != NULL) {
                state->role_list_open = false;
            }
        }
    }
}
