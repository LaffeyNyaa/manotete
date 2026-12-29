#ifndef MANO_GAME_NET_BOT_ITEM_OUTCOME_H
#define MANO_GAME_NET_BOT_ITEM_OUTCOME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/item/item_types.h"
#include "manotete/game/net/bot_brain_types.h"
#include "manotete/game/net/bot_item_outcome_types.h"
#include "manotete/game/net/protocol_item_types.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_types.h"

/// Rewrites one placeholder result of `action` into the item outcome.
void mano_bot_item_set_outcome(mano_bot_action_t *action,
                               const mano_bot_item_call_t *call,
                               mano_bot_tool_result_kind_t kind,
                               const char *text, size_t text_size,
                               const char *param, size_t param_size,
                               const char *target, size_t target_size);

/// Turns one refused action into the text the model reads back.
void mano_bot_item_set_error(mano_bot_action_t *action,
                             const mano_bot_item_call_t *call,
                             mano_item_error_t error);

/// @return Ids of items lying on `scene`'s floor in definition order.
mano_uint32_list_t
mano_bot_item_floor_ids(const mano_item_definition_list_t *items,
                        int32_t scene);

/// @return Borrowed definition with `id`, or NULL.
const mano_item_definition_t *
mano_bot_item_find_definition(const mano_item_definition_list_t *items,
                              uint32_t id);

/// @return Borrowed definition the search moved to the searcher, or NULL.
const mano_item_definition_t *
mano_bot_item_found(const mano_item_definition_list_t *items,
                    const mano_uint32_list_t *floor_ids, int32_t scene);

/// Writes the outcome of a finished search.
void mano_bot_item_set_search_outcome(mano_bot_action_t *action,
                                      const mano_bot_item_call_t *call,
                                      const mano_item_definition_t *picked);

/// @return Same-scene presences one give may name, in room resolution order.
mano_bot_item_target_list_t mano_bot_item_targets(
    const mano_server_peer_list_t *peers, const mano_server_bot_list_t *bots,
    const mano_server_role_list_t *roles, const mano_server_bot_t *bot);

/// Resolves the receiver of a give, writing its stored spelling to
/// `out_target_name`; sets `*out_self` when the name folded to the bot itself.
/// @return Receiver id, or 0 when nobody present carries that name.
uint32_t mano_bot_item_resolve_target(const mano_server_peer_list_t *peers,
                                      const mano_server_bot_list_t *bots,
                                      const mano_server_role_list_t *roles,
                                      const mano_server_bot_t *bot,
                                      const mano_bot_item_call_t *call,
                                      char *out_target_name,
                                      size_t out_capacity, bool *out_self);

/// Writes the refusal for a give aimed at self or nobody present.
bool mano_bot_item_give_target_ready(mano_bot_action_t *action,
                                     const mano_bot_item_call_t *call,
                                     uint32_t self_id, uint32_t target_id);

/// Writes the outcome of a successful targeted action.
void mano_bot_item_set_action_outcome(mano_bot_action_t *action,
                                      const mano_bot_item_call_t *call,
                                      const mano_item_definition_t *entry,
                                      const char *target_name,
                                      size_t target_size);

#endif // MANO_GAME_NET_BOT_ITEM_OUTCOME_H
