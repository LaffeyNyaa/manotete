#ifndef MANOTETE_GAME_NET_SERVER_BOT_OPS_H
#define MANOTETE_GAME_NET_SERVER_BOT_OPS_H

#include <string_view>

namespace manotete::game::net {
struct server_bot;

/// Lifecycle and identity operations owned by the computer-player state.
class server_bot_ops {
  public:
    static void bot_brain_prepare(server_bot &bot);
    static void bot_brain_detach(server_bot &bot);
    static void bot_fold_entries(server_bot &bot);

    /// Keeps the unfolded tail one call would bundle within its own ceiling,
    /// without ever throwing a line away that the model has not read yet: the
    /// tail is folded into the transcript first, so the lines stay in the
    /// conversation and the 100K compression can still summarize them, and only
    /// the folded entries the transcript already holds get dropped. A script
    /// playback pushes a line per beat and makes no call, so the fold that
    /// normally trims the context never runs meanwhile, and a long story would
    /// otherwise grow the host's copy without bound. A tail that ends inside a
    /// reply's own tool traffic is left alone, because a fold there would
    /// splice a user message between an assistant call and its tool results.
    static void bot_cap_unfolded(server_bot &bot);

    /// Drops the audio waits and the deferred move one bot holds, because a
    /// fresh brain, a finished call or a departure makes waits on old streams
    /// unable to complete on time; a move the caller still wants must be
    /// re-asked for.
    static void bot_reset_voice_wait(server_bot &bot);

    /// Copies a bot's identity into the wire presence the room lists it under.
    static void bot_refresh_identity(server_bot &bot);

    static void log_call_failure(const server_bot &bot, std::string_view error);
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOT_OPS_H
