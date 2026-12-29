#ifndef MANO_GAME_NET_SERVER_OPS_H
#define MANO_GAME_NET_SERVER_OPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_resource_types.h"
#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/server_state.h"

/// The wire message for one catalog row; its resource marks availability.
mano_message_catalog_entry_t
mano_catalog_message(const mano_server_catalog_entry_t *entry,
                     const mano_server_resource_t *resource);

/// @return The name a presence is listed under, caller frees it.
char *mano_presence_name(const mano_message_player_t *info);

/// @return 1 when both `enabled` and `online`, otherwise 0.
uint8_t mano_online_flag(bool enabled, bool online);

/// @return True when `rel` is a flat ZIP directly under
/// `room-scripts/snapshots/`.
bool mano_script_snapshot_rel_valid(const char *rel, size_t rel_size);

/// @return Whether the room may take one more member.
mano_join_admission_t mano_admit_member(bool already_joined, uint32_t members,
                                        uint32_t capacity);

/// @return Everyone counted against room capacity: entered peers plus bots.
uint32_t mano_member_slots(const mano_server_peer_list_t *peers,
                           size_t bot_count);

/// @return Whether reserving `bytes` still fits the partial-upload budget.
bool mano_upload_budget_fits(size_t used, size_t bytes);

/// @return True when `sent` already records `hash` inside the need grace
/// window.
bool mano_transfer_recent_match(const mano_server_sent_transfer_t *sent,
                                const uint8_t hash[MANO_HASH_SIZE],
                                uint64_t now);

/// @return True while `peer` still occupies a slot during disconnect grace.
bool mano_holds_slot(const mano_server_peer_t *peer);

#endif // MANO_GAME_NET_SERVER_OPS_H
