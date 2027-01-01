#ifndef MANO_GAME_UI_SCREEN_ASSET_LIFECYCLE_H
#define MANO_GAME_UI_SCREEN_ASSET_LIFECYCLE_H

#include <stddef.h>

#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/core/text_list_types.h"

typedef struct mano_game mano_game_t;

/// Appends `relative` of `relative_size` bytes unless it is empty, so a
/// missing thumbnail never asks the cache for the empty path.
void mano_screen_asset_lifecycle_append_texture(const mano_text_list_t *paths,
                                                const char *relative,
                                                size_t relative_size);

/// @return The relative asset paths the screen at `target` draws; the caller
/// releases the list with `mano_text_list_destroy`.
mano_text_list_t
mano_screen_asset_lifecycle_screen_textures(const mano_game_t *game,
                                            mano_screen_t target);

/// Clears the readiness flags and preview state of the screen left behind.
void mano_screen_asset_lifecycle_reset_screen_view(const mano_game_t *game,
                                                   mano_screen_t from);

#endif // MANO_GAME_UI_SCREEN_ASSET_LIFECYCLE_H
