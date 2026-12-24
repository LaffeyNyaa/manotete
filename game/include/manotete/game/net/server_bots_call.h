#ifndef MANOTETE_GAME_NET_SERVER_BOTS_CALL_H
#define MANOTETE_GAME_NET_SERVER_BOTS_CALL_H

#include <cstdint>

#include "manotete/game/net/server_bots.h"

/// The model-call half of a bot's brain: starting one call and collecting the
/// finished one. The lifecycle source owns the schedule, so these two entry
/// points stay declared here for it.
namespace manotete::game::net {
/// The base heartbeat between two model calls of one bot; a heard utterance
/// can pull the next call earlier through `next_call_ticks`.
extern const std::uint64_t bot_call_interval_ms;
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_CALL_H
