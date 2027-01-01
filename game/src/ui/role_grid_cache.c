#include "manotete/game/ui/role_grid_cache.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/package_flow.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/screen_types.h"

struct mano_role_grid_cache {
    size_t characters;
    size_t revision;
    mano_playable_role_list_t roles;
    mano_card_view_list_t cards;
};

static bool same_role(const mano_playable_role_t *left,
                      const mano_playable_role_t *right) {
    if (left->local_index != right->local_index ||
        left->resource_owner != right->resource_owner ||
        left->has_local != right->has_local ||
        left->has_preview_hash != right->has_preview_hash ||
        left->unique != right->unique || left->taken != right->taken ||
        memcmp(left->color, right->color, sizeof(left->color)) != 0 ||
        memcmp(left->preview_hash, right->preview_hash,
               sizeof(left->preview_hash)) != 0) {
        return false;
    }

    const char *left_id = left->id != NULL ? left->id : "";
    const char *right_id = right->id != NULL ? right->id : "";
    const char *left_name = left->name != NULL ? left->name : "";
    const char *right_name = right->name != NULL ? right->name : "";
    const char *left_preview = left->preview != NULL ? left->preview : "";
    const char *right_preview = right->preview != NULL ? right->preview : "";

    return strcmp(left_id, right_id) == 0 &&
           strcmp(left_name, right_name) == 0 &&
           strcmp(left_preview, right_preview) == 0;
}

static bool same_roles(const mano_playable_role_list_t *left,
                       const mano_playable_role_list_t *right) {
    if (left->count != right->count) {
        return false;
    }

    for (size_t index = 0; index < left->count; ++index) {
        if (!same_role(&left->items[index], &right->items[index])) {
            return false;
        }
    }

    return true;
}

mano_role_grid_cache_t *mano_role_grid_cache_create(void) {
    return calloc(1, sizeof(mano_role_grid_cache_t));
}

void mano_role_grid_cache_destroy(mano_role_grid_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    free(cache->roles.items);
    mano_card_view_list_destroy(&cache->cards);
    free(cache);
}

const mano_playable_role_list_t *
mano_role_grid_cache_synced_roles(mano_role_grid_cache_t *cache,
                                  const mano_playable_role_list_t *source,
                                  const mano_game_t *game) {
    if (cache == NULL) {
        return source;
    }

    if (source != NULL) {
        if (!same_roles(source, &cache->roles)) {
            free(cache->roles.items);
            memset(&cache->roles, 0, sizeof(cache->roles));

            cache->roles.items =
                malloc(source->count * sizeof(*cache->roles.items));

            if (cache->roles.items != NULL) {
                cache->roles.count = source->count;
                cache->roles.capacity = source->count;

                memcpy(cache->roles.items, source->items,
                       source->count * sizeof(*source->items));
            }
        }

        return source;
    }

    const mano_character_list_t *characters = mano_store_characters(
        (mano_store_t *)mano_game_data((mano_game_t *)game));

    const size_t count = characters != NULL ? characters->count : 0;

    const size_t revision =
        mano_package_flow_revision(mano_game_packages((mano_game_t *)game));

    if (cache->characters != count || cache->revision != revision) {
        cache->characters = count;
        cache->revision = revision;
    }

    return &cache->roles;
}

static mano_image_t role_image(const mano_game_t *game,
                               const mano_playable_role_t *role) {
    mano_image_t result = {MANO_TEXTURE_NONE, 0, 0};

    if (role->preview == NULL || role->preview[0] == '\0') {
        return result;
    }

    result.texture =
        mano_asset_cache_texture(mano_game_assets((mano_game_t *)game),
                                 role->preview, strlen(role->preview));

    if (result.texture == MANO_TEXTURE_NONE) {
        return result;
    }

    const mano_pixel_size_t size = mano_renderer_texture_size(
        mano_game_gpu((mano_game_t *)game), result.texture);

    result.width = size.width;
    result.height = size.height;
    return result;
}

const mano_card_view_list_t *
mano_role_grid_cache_refresh_cards(mano_role_grid_cache_t *cache,
                                   const mano_game_t *game,
                                   const mano_playable_role_list_t *roles) {
    if (cache == NULL || roles == NULL) {
        return NULL;
    }

    cache->cards.count = 0;

    for (size_t index = 0; index < roles->count; ++index) {
        const mano_playable_role_t *role = &roles->items[index];
        const mano_image_t asset = role_image(game, role);
        mano_card_view_t card = mano_card_view_defaults();
        card.name = role->name;
        card.name_size = role->name != NULL ? strlen(role->name) : 0;
        card.image = asset.texture;
        card.image_aspect = mano_image_aspect(&asset);
        card.fit = MANO_CARD_FIT_CONTAIN;

        card.name_tint =
            (mano_color_t){role->color[0], role->color[1], role->color[2], 255};

        card.disabled = role->taken;

        if (mano_card_view_list_push(&cache->cards, &card) != MANO_OK) {
            break;
        }
    }

    return &cache->cards;
}
