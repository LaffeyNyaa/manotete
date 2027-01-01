#ifndef MANO_GAME_UI_STAGE_IMAGE_RESOLVER_H
#define MANO_GAME_UI_STAGE_IMAGE_RESOLVER_H

#include <stddef.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_renderer mano_renderer_t;

/// Resolves `texture` into `image` and reports whether it may be drawn; a
/// texture that is missing or not resident leaves `image` empty.
bool mano_stage_image_resolver_resolve(const mano_renderer_t *gpu,
                                       mano_texture_id_t texture,
                                       mano_play_stage_image_t *image);

/// Resolves an asset path through the game's cache and its texture size.
/// @param game Game supplying the renderer and asset cache.
/// @param path Borrowed relative asset path.
/// @param path_size Byte length of `path`.
/// @param image Receives the resolved texture and its pixel size.
/// @return True when the texture is resident and has a positive size.
bool mano_stage_image_resolver_resolve_path(const mano_game_t *game,
                                            const char *path, size_t path_size,
                                            mano_play_stage_image_t *image);

#endif // MANO_GAME_UI_STAGE_IMAGE_RESOLVER_H
