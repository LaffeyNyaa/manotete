#ifndef MANO_GAME_NET_SERVER_H
#define MANO_GAME_NET_SERVER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_scripts.h"
#include "manotete/game/net/server_state.h"

/// Admission wait reason for `peer` measured against the room.
mano_accept_view_t mano_server_accept_view_of(mano_server_state_t *state,
                                              mano_server_peer_t *peer);

/// Sends an unchanged wait status to `peer` only once.
void mano_server_accept_send_wait(mano_server_state_t *state,
                                  mano_server_peer_t *peer);

/// @return True when one ready peer can enter the room now.
bool mano_server_accept_try(mano_server_state_t *state);

/// Checks an admin login against the configured password with backoff.
void mano_server_handle_admin_login(mano_server_state_t *state,
                                    uint32_t peer_id, const char *password,
                                    size_t password_size);

/// Kicks `target` when `peer_id` is an admin.
void mano_server_handle_kick(mano_server_state_t *state, uint32_t peer_id,
                             uint32_t target);

/// Handles a room-wide text broadcast from an admin.
void mano_server_handle_broadcast(mano_server_state_t *state, uint32_t peer_id,
                                  const char *text, size_t text_size);

/// Handles Hello, Join and Enter messages from `peer_id`.
void mano_server_handle_hello(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_hello_t *hello);

void mano_server_handle_join(mano_server_state_t *state, uint32_t peer_id);

void mano_server_handle_enter(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_claim_t *claim);

/// Handles player commands from `peer_id`.
void mano_server_handle_chat(mano_server_state_t *state, uint32_t peer_id,
                             const mano_message_chat_t *chat);

void mano_server_handle_move(mano_server_state_t *state, uint32_t peer_id,
                             const mano_message_move_t *move);

void mano_server_handle_teleport(mano_server_state_t *state, uint32_t peer_id,
                                 const mano_message_teleport_t *teleport);

void mano_server_handle_stand(mano_server_state_t *state, uint32_t peer_id,
                              const mano_message_stand_t *stand);

void mano_server_handle_expression(mano_server_state_t *state, uint32_t peer_id,
                                   const mano_message_expression_t *expression);

/// Handles item admin requests and player item actions.
void mano_server_handle_item_list_request(mano_server_state_t *state,
                                          uint32_t peer_id);

void mano_server_handle_item_create(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size);

void mano_server_handle_item_update(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size);

void mano_server_handle_item_delete(mano_server_state_t *state,
                                    uint32_t peer_id, uint32_t id);

void mano_server_handle_item_action(
    mano_server_state_t *state, uint32_t peer_id,
    const mano_message_item_action_request_t *request);

/// Runs one authoritative item action for a peer or bot.
mano_item_error_t mano_server_item_action(mano_server_state_t *state,
                                          uint32_t player_id,
                                          mano_item_action_kind_t kind,
                                          mano_item_action_request_t request);

/// @return True when `player_id` may search its scene again now.
bool mano_server_item_search_ready(const mano_server_state_t *state,
                                   uint32_t player_id);

void mano_server_handle_item_sync_confirm(mano_server_state_t *state,
                                          uint32_t peer_id,
                                          uint32_t generation);

/// Advances partial uploads and handles upload packets.
void mano_server_service_uploads(mano_server_state_t *state);

void mano_server_handle_upload_part(mano_server_state_t *state,
                                    uint32_t peer_id, const void *data,
                                    size_t size);

void mano_server_handle_upload_done(mano_server_state_t *state,
                                    uint32_t peer_id);

void mano_server_handle_resource_need(mano_server_state_t *state,
                                      uint32_t peer_id,
                                      const uint8_t hash[MANO_HASH_SIZE]);

/// Streams queued resource chunks to all peers.
void mano_server_update_downloads(mano_server_state_t *state);

/// Reclaims unreferenced resources and logs the resident footprint.
void mano_server_reclaim_resources(mano_server_state_t *state);

void mano_server_log_memory(mano_server_state_t *state);

/// Rejects `peer_id` with a localized reason key and schedules its disconnect.
void mano_server_reject_peer(mano_server_state_t *state, uint32_t peer_id,
                             const char *reason_key, size_t reason_size);

/// Sends a room snapshot when the merge interval has elapsed.
void mano_server_broadcast_room(mano_server_state_t *state);

#endif // MANO_GAME_NET_SERVER_H
