#ifndef MANO_GAME_NET_SERVER_CATALOG_H
#define MANO_GAME_NET_SERVER_CATALOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/protocol_resource_types.h"
#include "manotete/game/net/server_state.h"

/// Inserts or refreshes one catalog row from an upload offer, enforcing the
/// global and per-owner ceilings and rebuilding the lookup tables.
/// @return OK when the row was registered.
mano_status_t mano_server_catalog_add(mano_server_state_t *state,
                                      const mano_message_upload_offer_t *offer,
                                      uint32_t provider);

/// Removes every catalog row owned by `owner`.
void mano_server_catalog_remove_owner(mano_server_state_t *state,
                                      uint32_t owner);

/// Encodes up to `MANO_CATALOG_BATCH_LIMIT` rows starting at `offset` into the
/// scratch packet and sends it to `peer_id`; returns the next offset.
size_t mano_server_catalog_send_batch(mano_server_state_t *state,
                                      uint32_t peer_id, size_t offset);

/// Sends the whole catalog to `peer_id` in batches, plus the catalog end.
void mano_server_catalog_send_all(mano_server_state_t *state, uint32_t peer_id);

#endif // MANO_GAME_NET_SERVER_CATALOG_H
