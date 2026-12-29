#ifndef MANO_GAME_UI_ROLE_GRID_CACHE_H
#define MANO_GAME_UI_ROLE_GRID_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/roles_types.h"
#include "manotete/game/ui/card_list_page.h"

typedef struct mano_game mano_game_t;
typedef struct mano_role_grid_cache mano_role_grid_cache_t;

/// Caches the role catalog and the card descriptors of the role grid, which
/// change only when a room event rewrites the catalog or the library changes.
mano_role_grid_cache_t *mano_role_grid_cache_create(void);

/// Releases the roles and card descriptors held by `cache`. NULL is a no-op.
void mano_role_grid_cache_destroy(mano_role_grid_cache_t *cache);

/// Returns the catalog the grid should draw: `source` when the session owns an
/// authoritative copy, otherwise a rebuilt copy refreshed when the library or
/// the package revision changes.
/// @param cache Cache owning the rebuilt copy.
/// @param source Borrowed authoritative catalog, or NULL.
/// @param game Game supplying the library and store revision.
/// @return Borrowed role list valid until the next refresh.
const mano_playable_role_list_t *
mano_role_grid_cache_synced_roles(mano_role_grid_cache_t *cache,
                                  const mano_playable_role_list_t *source,
                                  const mano_game_t *game);

/// Rebuilds the card descriptors from `roles`, sizing each preview from its
/// uploaded texture and tinting its name with the role's configured color.
/// @return Borrowed card list owned by `cache`.
const mano_card_view_list_t *
mano_role_grid_cache_refresh_cards(mano_role_grid_cache_t *cache,
                                   const mano_game_t *game,
                                   const mano_playable_role_list_t *roles);

#endif // MANO_GAME_UI_ROLE_GRID_CACHE_H
