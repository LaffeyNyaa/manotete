#ifndef MANOTETE_GAME_NET_BOT_VOICE_WAIT_QUEUE_H
#define MANOTETE_GAME_NET_BOT_VOICE_WAIT_QUEUE_H

#include <cstddef>
#include <cstdint>

#include "manotete/game/net/server_bots.h"

namespace manotete::game::net::detail {
/// The ring of utterances one bot is still waiting on, and the single call
/// timer that wait feeds: an utterance is readable once its stream finished, so
/// a bot answers only after it actually heard the line, and a wait that carries
/// no utterance instead schedules the next round after the scene's cooldown.
class bot_voice_wait_queue {
  public:
    /// Moves `bot`'s call timer back to `trigger_at`, which never pushes an
    /// already earlier timer later.
    /// @param bot Bot player state and its configured behaviour.
    /// @param trigger_at Ticks value the bot's next call must not pass.
    static void schedule_call(server_bot &bot, std::uint64_t trigger_at);

    /// The wait slot `ordinal` places from the queue's head, so a resolver can
    /// compact the ring in place.
    /// @param bot Bot player state and its configured behaviour.
    /// @param ordinal Zero-based position measured from the head.
    /// @return The addressed wait slot.
    /// @throws std::out_of_range when `ordinal` runs past the ring capacity.
    [[nodiscard]] static bot_voice_wait &slot(server_bot &bot,
                                              std::size_t ordinal);

    /// Adds one wait, dropping the oldest when the ring is full; a wait that
    /// names no utterance instead schedules the round after `cooldown_end`.
    /// @param bot Bot player state and its configured behaviour.
    /// @param wait The utterance and scene the bot still has to hear.
    /// @param cooldown_end Ticks value the scene's cooldown ends at.
    static void push(server_bot &bot, const bot_voice_wait &wait,
                     std::uint64_t cooldown_end);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_VOICE_WAIT_QUEUE_H
