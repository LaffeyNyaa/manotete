#include "manotete/game/net/accept_wait.h"

#include <cstdint>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/voice_prep.h"

namespace manotete::game::net {

accept_wait accept_wait_progress_of(const accept_progress &progress) {
    if (!progress.ready) {
        return accept_wait::Ready;
    }

    if (progress.missing != 0) {
        return accept_wait::Resources;
    }

    return progress.uploads_complete ? accept_wait::None : accept_wait::Uploads;
}

accept_wait accept_wait_of_voice(voice_gate_block voice) {
    switch (voice) {
    case voice_gate_block::RoleUnknown:
        return accept_wait::VoiceRole;

    case voice_gate_block::PrintPending:
        return accept_wait::VoicePrint;

    default:
        return accept_wait::None;
    }
}

} // namespace manotete::game::net
