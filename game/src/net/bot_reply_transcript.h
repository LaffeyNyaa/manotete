#ifndef MANOTETE_GAME_NET_BOT_REPLY_TRANSCRIPT_H
#define MANOTETE_GAME_NET_BOT_REPLY_TRANSCRIPT_H

#include <cstddef>
#include <string_view>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/server_bots.h"

namespace manotete::game::net::detail {
/// The transcript bookkeeping of one finished bot call: the reported usage is
/// recorded, the assistant turn is opened before its tools run, and a turn the
/// room refused is dropped again so the model never reads a line that was
/// never spoken.
class bot_reply_transcript {
  public:
    /// @param bot Bot player state that receives the reported usage.
    /// @param usage The usage the finished call reported.
    static void record_usage(server_bot &bot,
                             const engine::online::chat_usage &usage);

    /// Releases the strings of a finished call result, keeping its capacity out
    /// of the bot's next round.
    /// @param result The finished call whose payload is dropped.
    static void release_call_result(bot_call_result &result);

    /// Folds the pending entries and appends the assistant turn carrying the
    /// reply and its tool calls.
    /// @param bot Bot player state whose transcript is extended.
    /// @param result The finished call that produced the reply.
    /// @param reply_text The cleaned body the round speaks.
    /// @return The index of the assistant turn inside `bot.messages`.
    /// @throws std::bad_alloc when the transcript grows.
    [[nodiscard]] static std::size_t open_reply(server_bot &bot,
                                                const bot_call_result &result,
                                                std::string_view reply_text);

    /// Drops a reply the room refused to speak.
    /// @param bot Bot player state whose transcript is trimmed.
    /// @param assistant_index The index opened by `open_reply`.
    static void drop_refused_reply(server_bot &bot,
                                   std::size_t assistant_index);

    /// Counts a failed compression, rebuilding the transcript from the system
    /// prompt once two fail in a row.
    /// @param bot Bot player state whose compression streak is advanced.
    static void note_compression_failure(server_bot &bot);
};
} // namespace manotete::game::net::detail

#endif // MANOTETE_GAME_NET_BOT_REPLY_TRANSCRIPT_H
