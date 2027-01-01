#ifndef MANO_GAME_NET_SERVER_STATE_ACCESSORS_H
#define MANO_GAME_NET_SERVER_STATE_ACCESSORS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/server_state.h"

/// @return Borrowed peer with `id`, or NULL.
mano_server_peer_t *mano_server_peer_by_id(mano_server_data_t *data,
                                           uint32_t id);

/// @return Borrowed const peer with `id`, or NULL.
const mano_server_peer_t *
mano_server_peer_by_id_const(const mano_server_data_t *data, uint32_t id);

/// @return Borrowed peer owning `net_peer`, or NULL.
mano_server_peer_t *mano_server_peer_by_net(mano_server_data_t *data,
                                            const mano_net_peer_t *net_peer);

/// @return The catalog row owned by `owner` with `rel`, or NULL.
mano_server_catalog_entry_t *mano_server_catalog_find(mano_server_data_t *data,
                                                      uint32_t owner,
                                                      const char *rel,
                                                      size_t rel_size);

/// @return The catalog row carrying `hash`, or NULL.
mano_server_catalog_entry_t *
mano_server_catalog_find_hash(mano_server_data_t *data,
                              const uint8_t hash[MANO_HASH_SIZE]);

/// @return The resource carrying `hash`, or NULL.
mano_server_resource_t *
mano_server_resource_by_hash(mano_server_data_t *data,
                             const uint8_t hash[MANO_HASH_SIZE]);

/// @return The unique role played by `character_id`, or NULL.
mano_server_role_t *mano_server_role_by_id(mano_server_data_t *data,
                                           const char *character_id,
                                           size_t character_id_size);

/// @return The player info of `id` wherever it lives: a peer, a bot or a
/// virtual role. Zeroed when unknown.
mano_message_player_t mano_server_info_of(const mano_server_data_t *data,
                                          uint32_t id);

/// @return Number of members counted against room capacity.
uint32_t mano_server_member_count(const mano_server_data_t *data);

/// @return True when `peer` may be counted as an entered room member.
bool mano_server_is_member(const mano_server_peer_t *peer);

/// Fills `out` with the room snapshot for a peer; `out->count` is set to the
/// real number of slots used.
void mano_server_build_room_state(const mano_server_data_t *data,
                                  mano_message_room_state_t *out);

/// @return Number of catalog rows currently missing on disk.
uint32_t mano_server_missing_resources(const mano_server_data_t *data);

/// @return Total bytes of available resources in the catalog.
uint64_t mano_server_available_bytes(const mano_server_data_t *data);

#endif // MANO_GAME_NET_SERVER_STATE_ACCESSORS_H
