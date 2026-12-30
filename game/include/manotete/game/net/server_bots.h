#ifndef MANO_GAME_NET_SERVER_BOTS_H
#define MANO_GAME_NET_SERVER_BOTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol_bot_types.h"
#include "manotete/game/net/server_bots_types.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/server_types.h"

/// @return Ids of bots whose providing peer disappeared from `peers`.
mano_uint32_list_t mano_orphaned_bot_ids(const mano_server_bot_list_t *bots,
                                         const mano_server_peer_list_t *peers);

/// @return True when a voice spoken in `from` can be heard in `to` on `map`.
bool mano_bot_scenes_audible(const mano_map_t *map, int32_t from, int32_t to);

/// @return True while `status` occupies a room slot.
bool mano_bot_in_room(uint8_t status);

/// @return True when `utterance` spoken in `scene` at `x, y, z` reaches `bot`.
bool mano_bot_utterance_perceived(const mano_server_bot_t *bot,
                                  uint32_t utterance, int32_t scene, float x,
                                  float y, float z);

/// @return The display name of `bot`, caller frees.
char *mano_bot_display_name(const mano_server_bot_t *bot);

/// @return Owned list of preset names of `bot`.
mano_string_list_t mano_bot_preset_names(const mano_server_bot_t *bot);

/// @return Wire bot state of `bot`.
mano_message_bot_state_t mano_bot_state_of(const mano_server_bot_t *bot);

/// @return Nameable presences on the joined `peers` list.
mano_bot_presence_list_t
mano_bot_presences(const mano_server_peer_list_t *peers,
                   const mano_server_bot_list_t *bots);

/// Resolves the speech a bot reply publishes.
mano_bot_reply_speech_t
mano_bot_reply_speech_resolve(const mano_server_bot_t *bot, const char *text,
                              size_t text_size, uint32_t utterance,
                              int32_t scene);

/// The host-side computer-player brain controller. Owns the bots' model calls,
/// voice waits and transcript folding; borrows the shared server data.
typedef struct mano_server_bots mano_server_bots_t;

mano_server_bots_t *mano_server_bots_create(mano_server_data_t *data);
void mano_server_bots_destroy(mano_server_bots_t *bots);

/// Adds a bot playing the role at `role_index`, provided by `resource_peer`.
/// @return The new bot's player id, or 0 on failure.
uint32_t mano_server_bots_add(mano_server_bots_t *controller, size_t role_index,
                              uint32_t resource_peer);

/// Removes the bot with `player_id` through the ordinary room removal path.
void mano_server_bots_remove(mano_server_bots_t *controller,
                             uint32_t player_id);

/// Removes every bot whose providing peer left.
void mano_server_bots_drop_orphans(mano_server_bots_t *controller,
                                   uint32_t disconnected_peer);

/// Advances bot brains, outstanding model calls and pending voice waits.
void mano_server_bots_update(mano_server_bots_t *controller);

/// @return Borrowed bot list.
mano_server_bot_list_t *mano_server_bots_list(mano_server_bots_t *controller);

/// @return Borrowed bot with `player_id`, or NULL.
mano_server_bot_t *mano_server_bots_by_id(mano_server_bots_t *controller,
                                          uint32_t player_id);

/// Handles an admin's request to add one bot from a claim.
void mano_server_handle_bot_add(mano_server_state_t *state, uint32_t peer_id,
                                const mano_message_claim_t *claim);

/// Handles an admin's bot list request.
void mano_server_handle_bot_list(mano_server_state_t *state, uint32_t peer_id);

/// Handles an admin's bot history request.
void mano_server_handle_bot_history(mano_server_state_t *state,
                                    uint32_t peer_id,
                                    const mano_message_bot_request_t *request);

#endif // MANO_GAME_NET_SERVER_BOTS_H
