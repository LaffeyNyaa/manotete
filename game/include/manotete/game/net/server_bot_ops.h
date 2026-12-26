#ifndef MANOTETE_GAME_NET_SERVER_BOT_OPS_H
#define MANOTETE_GAME_NET_SERVER_BOT_OPS_H

namespace manotete::game::net {
struct server_bot;

/// Lifecycle and identity operations owned by the computer-player state.
class server_bot_ops {
  public:
    static void bot_brain_prepare(server_bot &bot);
    static void bot_brain_detach(server_bot &bot);
    static void bot_fold_entries(server_bot &bot);
    static void bot_cap_unfolded(server_bot &bot);
    static void bot_reset_voice_wait(server_bot &bot);
    static void bot_refresh_identity(server_bot &bot);
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOT_OPS_H
