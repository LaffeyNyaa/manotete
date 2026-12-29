#ifndef MANO_GAME_NET_TOOL_CALL_APPLIER_H
#define MANO_GAME_NET_TOOL_CALL_APPLIER_H

#include <stdint.h>

#include "manotete/engine/online/chat_types.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/net/bot_brain_types.h"

/// Turns the tool calls of one reply into room actions against the scene the
/// bot stood in when it replied. An unparsable argument or unknown tool becomes
/// a failure result instead of aborting the reply.
mano_bot_action_t mano_tool_call_apply(const mano_chat_tool_call_list_t *calls,
                                       const mano_map_t *map, int32_t scene,
                                       const mano_bot_repertoire_t *repertoire);

#endif // MANO_GAME_NET_TOOL_CALL_APPLIER_H
