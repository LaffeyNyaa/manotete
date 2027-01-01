#ifndef MANO_GAME_NET_SERVER_BOTS_SYNC_H
#define MANO_GAME_NET_SERVER_BOTS_SYNC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_bots.h"

/// @return True when `owner`'s catalog row `rel` points at an available file.
bool mano_server_catalog_rel_available(mano_server_data_t *data, uint32_t owner,
                                       const char *rel, size_t rel_size);

/// @return Borrowed path of `owner`'s catalog row `rel`, or NULL.
const char *mano_server_catalog_resource_path(mano_server_data_t *data,
                                              uint32_t owner, const char *rel,
                                              size_t rel_size);

/// @return Borrowed role `bot` occupies, or NULL when it holds none.
mano_server_role_t *mano_bot_held_role(mano_server_data_t *data,
                                       const mano_server_bot_t *bot);

/// Resolves `bot`'s voice and preset voice paths from the catalog.
void mano_bot_resolve_media_paths(mano_server_data_t *data,
                                  mano_server_bot_t *bot);

/// Lets `bot` occupy `role`, re-anchoring stumps, replaying history and
/// broadcasting the role table.
void mano_bot_take_role(mano_server_bots_t *controller, mano_server_bot_t *bot,
                        mano_server_role_t *role);

/// Publishes `character_id`'s host-library files into the catalog.
void mano_bot_publish_character(mano_server_data_t *data,
                                const char *character_id);

/// Registers completed character publish batches.
void mano_collect_bot_publishes(mano_server_data_t *data);

/// Reads `bot`'s published character document and lets it enter the room.
/// @return OK once the bot is in the room.
mano_status_t mano_bot_enter(mano_server_bots_t *controller,
                             mano_server_bot_t *bot);

/// Synchronizes bot voice waits and provider presence with the peer list.
void mano_server_bots_sync(mano_server_bots_t *controller,
                           const mano_server_peer_list_t *peers);

#endif // MANO_GAME_NET_SERVER_BOTS_SYNC_H
