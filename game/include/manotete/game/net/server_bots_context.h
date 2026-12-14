#ifndef MANOTETE_GAME_NET_SERVER_BOTS_CONTEXT_H
#define MANOTETE_GAME_NET_SERVER_BOTS_CONTEXT_H

#include "manotete/game/net/server_bots.h"

/** Context folding shared by the brain's call and lifecycle sources. A call
    copies what the bot experienced since the last fold into the provider
    transcript before it builds its request, while the lifecycle sources reset
    the same watermark, so one definition keeps both halves in step. */
namespace manotete::game::net {
/** Copies every context entry the transcript does not hold yet into it, in
    ordinal order, then caps the retained host-side window. */
void bot_fold_entries(server_bot &bot);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_BOTS_CONTEXT_H
