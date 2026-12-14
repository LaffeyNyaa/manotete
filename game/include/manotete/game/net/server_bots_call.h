#ifndef MANOTETE_GAME_NET_SERVER_BOTS_CALL_H
#define MANOTETE_GAME_NET_SERVER_BOTS_CALL_H

#include <cstdint>

#include "manotete/game/net/server_bots.h"

/** The model-call half of a bot's brain: starting one call and collecting the
    finished one. The lifecycle source owns the schedule, so these two entry
    points stay declared here for it. */
namespace manotete::game::net {
/** The base heartbeat between two model calls of one bot; a heard utterance
    can pull the next call earlier through `next_call_ticks`. */
extern const std::uint64_t bot_call_interval_ms;

/** Submits one model call to the room's worker pool; a bot with no worker pool
    or no chat client starts nothing, and a compression call carries no tools.
 */
void bot_start_call(server_state &state, server_bot &bot, bool compression,
                    std::uint64_t now);

/** Applies one call whose worker already reported it done, in the same tick
    order the brain has always used: the heartbeat resets before the finish, so
    a delivered utterance can still pull the next round earlier. A call whose
    occupancy grew starts the compression call. */
void bot_collect_call(server_state &state, server_bot &bot, std::uint64_t now);

/** Drops a call that finished while a script playback hid the room, because it
    answered a world the story has replaced; a call still running keeps its
    slot and is dropped by a later tick. */
void bot_discard_pending_call(server_state &state, server_bot &bot);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_CALL_H
