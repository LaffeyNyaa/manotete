#include "manotete/game/ui/stage_image_resolver.h"

#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"

static bool stage_image_ready(const mano_play_stage_image_t *image) {
    return image->texture != MANO_TEXTURE_NONE && image->width > 0.0F &&
           image->height > 0.0F;
}

bool mano_stage_image_resolver_resolve(const mano_renderer_t *gpu,
                                       mano_texture_id_t texture,
                                       mano_play_stage_image_t *image) {
    if (image == NULL) {
        return false;
    }

    if (texture == MANO_TEXTURE_NONE) {
        memset(image, 0, sizeof(*image));
        image->texture = MANO_TEXTURE_NONE;
        return false;
    }

    if (image->texture == texture) {
        return stage_image_ready(image);
    }

    const mano_pixel_size_t size = mano_renderer_texture_size(gpu, texture);

    if (size.width <= 0 || size.height <= 0) {
        memset(image, 0, sizeof(*image));
        image->texture = MANO_TEXTURE_NONE;
        return false;
    }

    image->texture = texture;
    image->width = (float)size.width;
    image->height = (float)size.height;
    return true;
}

bool mano_stage_image_resolver_resolve_path(const mano_game_t *game,
                                            const char *path, size_t path_size,
                                            mano_play_stage_image_t *image) {
    if (image == NULL) {
        return false;
    }

    if (path == NULL || path_size == 0 || game == NULL ||
        mano_game_assets(game) == NULL || mano_game_gpu(game) == NULL) {
        memset(image, 0, sizeof(*image));
        image->texture = MANO_TEXTURE_NONE;
        return false;
    }

    const mano_texture_id_t texture =
        mano_asset_cache_texture(mano_game_assets(game), path, path_size);

    return mano_stage_image_resolver_resolve(mano_game_gpu(game), texture,
                                             image);
}
