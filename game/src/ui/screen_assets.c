#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/screen_asset_lifecycle.h"
#include "manotete/game/ui/screen_host.h"

mano_image_t mano_screen_host_load_image(const mano_screen_host_t *host,
                                         const char *relative,
                                         size_t relative_size) {
    mano_image_t loaded = {
        .texture = MANO_TEXTURE_NONE, .width = 0, .height = 0};

    if (relative == NULL || relative_size == 0U) {
        return loaded;
    }

    const char *path =
        mano_screen_host_resolve_asset_path(host, relative, relative_size);

    const size_t path_size = strlen(path);
    mano_asset_cache_t *assets = mano_game_assets(mano_screen_host_owner(host));

    if (path_size == 0U || assets == NULL) {
        return loaded;
    }

    loaded.texture = mano_asset_cache_texture(assets, path, path_size);

    if (loaded.texture != MANO_TEXTURE_NONE) {
        const mano_pixel_size_t size = mano_renderer_texture_size(
            mano_game_gpu(mano_screen_host_owner(host)), loaded.texture);

        loaded.width = size.width;
        loaded.height = size.height;
    }

    return loaded;
}

bool mano_screen_host_paths_ready(const mano_screen_host_t *host,
                                  const mano_text_list_t *paths) {
    if (paths == NULL) {
        return true;
    }

    bool ready = true;
    mano_asset_cache_t *assets = mano_game_assets(mano_screen_host_owner(host));

    if (assets == NULL) {
        return false;
    }

    for (size_t index = 0U; index < paths->count; ++index) {
        const char *path = paths->items[index];
        const size_t path_size = strlen(path);

        const char *resolved =
            mano_screen_host_resolve_asset_path(host, path, path_size);

        const size_t resolved_size = strlen(resolved);

        mano_asset_cache_prefetch(assets, resolved, resolved_size);

        if (!mano_asset_cache_settled(assets, resolved, resolved_size)) {
            ready = false;
        }
    }

    return ready;
}

bool mano_screen_host_screen_assets_ready_cached(const mano_screen_host_t *host,
                                                 mano_screen_t target,
                                                 mano_text_list_t *paths,
                                                 size_t *revision) {
    if (paths == NULL || revision == NULL) {
        return false;
    }

    if (*revision != 0U && paths->count > 0U) {
        return mano_screen_host_paths_ready(host, paths);
    }

    *paths = mano_screen_asset_lifecycle_screen_textures(
        mano_screen_host_owner(host), target);

    *revision = 1U;
    return mano_screen_host_paths_ready(host, paths);
}

bool mano_screen_host_screen_assets_ready(const mano_screen_host_t *host,
                                          mano_screen_t target) {
    mano_text_list_t paths = mano_screen_asset_lifecycle_screen_textures(
        mano_screen_host_owner(host), target);

    const bool ready = mano_screen_host_paths_ready(host, &paths);

    mano_text_list_destroy(&paths);
    return ready;
}

void mano_screen_host_release_screen_assets(const mano_screen_host_t *host,
                                            mano_screen_t from) {
    mano_asset_cache_t *assets = mano_game_assets(mano_screen_host_owner(host));

    // The in-game server panel still shows the room thumbnail while the
    // session runs; leaving the session drops it.
    if (from != MANO_SCREEN_JOIN_GAME ||
        mano_game_session(mano_screen_host_owner(host)) == NULL) {
        if (assets != NULL) {
            mano_text_list_t paths =
                mano_screen_asset_lifecycle_screen_textures(
                    mano_screen_host_owner(host), from);

            for (size_t index = 0U; index < paths.count; ++index) {
                const char *path = paths.items[index];

                const char *resolved = mano_screen_host_resolve_asset_path(
                    host, path, strlen(path));

                mano_asset_cache_drop(assets, resolved, strlen(resolved));
            }

            mano_text_list_destroy(&paths);
        }
    }

    mano_screen_asset_lifecycle_reset_screen_view(mano_screen_host_owner(host),
                                                  from);
}
