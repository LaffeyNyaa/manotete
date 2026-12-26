#ifndef MANOTETE_GAME_NET_BOT_CONTEXT_TRIM_H
#define MANOTETE_GAME_NET_BOT_CONTEXT_TRIM_H

#include <cstddef>

#include "manotete/game/net/server_bots.h"

namespace manotete::game::net::detail {
/// The host-side copy of one bot's conversation and the budget it is kept
/// within: only entries the transcript already folded are ever dropped, so a
/// line the model has not read yet always survives until the next fold.
class bot_context_trim {
  public:
    /// The memory one entry costs, its own size plus both strings it carries.
    /// @param entry The context entry to measure.
    /// @return The accounted byte count.
    [[nodiscard]] static std::size_t
    entry_bytes(const bot_context_entry &entry);

    /// Drops the oldest folded entries until the context fits its byte budget,
    /// keeping every entry the transcript does not hold yet.
    /// @param bot Bot player state and its configured behaviour.
    static void trim(server_bot &bot);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_CONTEXT_TRIM_H
