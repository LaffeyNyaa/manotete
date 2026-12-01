#pragma once

#include <cstdint>

#include "mano/game/net/protocol.h"
#include "mano/game/net/voice_prep.h"

namespace mano::game::net {

/** What the host knows about one client's own loading progress. */
struct accept_progress {
    bool ready = false;
    std::uint32_t missing = 0;
    bool uploads_complete = false;
};

/** The reason a client's own progress holds it back, or None when it may enter
    as soon as the room may. */
inline accept_wait accept_wait_progress_of(const accept_progress &progress) {
    if (!progress.ready) {
        return accept_wait::Ready;
    }

    if (progress.missing != 0) {
        return accept_wait::Resources;
    }

    return progress.uploads_complete ? accept_wait::None : accept_wait::Uploads;
}

/** The wait reason pending voice work stands for. */
inline accept_wait accept_wait_of_voice(voice_gate_block voice) {
    switch (voice) {
    case voice_gate_block::RoleUnknown:
        return accept_wait::VoiceRole;

    case voice_gate_block::PrintPending:
        return accept_wait::VoicePrint;

    default:
        return accept_wait::None;
    }
}

/** The reason one client sees: its own progress first, then the first peer
    still loading, then its own pending voice work. The room enters together,
    so a client that has finished loading still waits for its slowest peer
    instead of entering alone. */
inline accept_wait accept_wait_of(accept_wait own, accept_wait peer,
                                  voice_gate_block voice) {
    if (own != accept_wait::None) {
        return own;
    }

    if (peer != accept_wait::None) {
        return peer;
    }

    return accept_wait_of_voice(voice);
}

} // namespace mano::game::net
