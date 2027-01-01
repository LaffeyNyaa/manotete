#ifndef MANO_GAME_UI_SCRIPT_ASSETS_H
#define MANO_GAME_UI_SCRIPT_ASSETS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;

/// The background and sprite paths one scene of the open script shows,
/// deduplicated; the caller releases the list with `mano_text_list_destroy`.
mano_text_list_t mano_script_scene_paths(const mano_game_t *game, size_t scene);

/// Every background and sprite path the open script shows, deduplicated; the
/// caller releases the list with `mano_text_list_destroy`.
mano_text_list_t mano_script_paths(const mano_game_t *game);

/// Requests the paths in the background, so a later `ready` finds them
/// decoding instead of starting them then.
void mano_script_prefetch(const mano_game_t *game,
                          const mano_text_list_t *paths);

/// @return True when every path is in VRAM or has stopped retrying.
bool mano_script_paths_ready(const mano_game_t *game,
                             const mano_text_list_t *paths);

#endif // MANO_GAME_UI_SCRIPT_ASSETS_H
