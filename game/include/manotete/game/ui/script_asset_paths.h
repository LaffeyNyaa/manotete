#ifndef MANO_GAME_UI_SCRIPT_ASSET_PATHS_H
#define MANO_GAME_UI_SCRIPT_ASSET_PATHS_H

#include <stddef.h>

#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_game mano_game_t;

/// Adds one path when the relative name is set.
/// @param game Game services supplying state, settings and engine handles.
/// @param paths List of absolute paths supplied by the caller.
/// @param relative Stored path of the asset relative to the user directory.
void mano_script_asset_paths_append(mano_game_t *game, mano_text_list_t *paths,
                                    const char *relative);

/// Adds a sprite per actor, falling back to the character's first expression
/// exactly like the stage, so the preview never stalls on a missing one.
void mano_script_asset_paths_append_sprites(
    mano_game_t *game, const mano_script_scene_entry_t *scene,
    mano_text_list_t *paths);

/// Adds the map image and every actor sprite of one scene.
void mano_script_asset_paths_append_scene(const mano_game_t *game,
                                          const mano_script_document_t *script,
                                          const mano_map_t *map, size_t index,
                                          mano_text_list_t *paths);

/// One actor repeats across the lines of a scene, so drop the repeats before a
/// per-frame `ready` walks the list.
void mano_script_asset_paths_dedupe(mano_text_list_t *paths);

#endif // MANO_GAME_UI_SCRIPT_ASSET_PATHS_H
