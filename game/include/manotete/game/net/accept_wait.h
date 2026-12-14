#ifndef MANOTETE_GAME_NET_ACCEPT_WAIT_H
#define MANOTETE_GAME_NET_ACCEPT_WAIT_H

#include <cstdint>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/voice_prep.h"

namespace manotete::game::net {
/** What the host knows about one client's own loading progress. */
struct accept_progress {
    bool ready = false;
    std::uint32_t missing = 0;
    bool uploads_complete = false;
};

/** The reason a client's own progress holds it back, or None when it may enter
    as soon as the room may. */
accept_wait accept_wait_progress_of(const accept_progress &progress);

/** The wait reason pending voice work stands for. */
accept_wait accept_wait_of_voice(voice_gate_block voice);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_ACCEPT_WAIT_H
