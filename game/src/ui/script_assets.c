#include "manotete/game/ui/script_assets.h"

#include <stddef.h>
#include <string.h>

#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_asset_paths.h"
#include "manotete/game/ui/script_editor_host.h"

mano_text_list_t mano_script_scene_paths(const mano_game_t *game,
                                         size_t scene) {
    mano_text_list_t paths;
    mano_text_list_init(&paths);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(mano_game_script_ui(game));

    if (script == NULL) {
        return paths;
    }

    mano_script_asset_paths_append_scene(
        game, script,
        mano_script_editor_host_bound_map(mano_game_script_ui(game)), scene,
        &paths);

    mano_script_asset_paths_dedupe(&paths);

    return paths;
}

mano_text_list_t mano_script_paths(const mano_game_t *game) {
    mano_text_list_t paths;
    mano_text_list_init(&paths);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(mano_game_script_ui(game));

    if (script == NULL) {
        return paths;
    }

    const mano_map_t *map =
        mano_script_editor_host_bound_map(mano_game_script_ui(game));

    for (size_t index = 0; index < script->scenes.count; ++index) {
        mano_script_asset_paths_append_scene(game, script, map, index, &paths);
    }

    mano_script_asset_paths_dedupe(&paths);

    return paths;
}

void mano_script_prefetch(const mano_game_t *game,
                          const mano_text_list_t *paths) {
    for (size_t index = 0; index < paths->count; ++index) {
        mano_asset_cache_prefetch(mano_game_assets(game), paths->items[index],
                                  strlen(paths->items[index]));
    }
}

bool mano_script_paths_ready(const mano_game_t *game,
                             const mano_text_list_t *paths) {
    return mano_screen_host_paths_ready(mano_game_screens_ui(game), paths);
}
