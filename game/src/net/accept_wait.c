#include "manotete/game/net/accept_wait.h"

mano_accept_wait_t
mano_accept_wait_progress_of(const mano_accept_progress_t *progress) {
    if (progress == NULL || !progress->ready) {
        return MANO_ACCEPT_WAIT_READY;
    }

    if (progress->missing != 0U) {
        return MANO_ACCEPT_WAIT_RESOURCES;
    }

    return progress->uploads_complete ? MANO_ACCEPT_WAIT_NONE
                                      : MANO_ACCEPT_WAIT_UPLOADS;
}

mano_accept_wait_t mano_accept_wait_of_voice(mano_voice_gate_block_t voice) {
    return voice == MANO_VOICE_GATE_ROLE_UNKNOWN ? MANO_ACCEPT_WAIT_VOICE_ROLE
                                                 : MANO_ACCEPT_WAIT_NONE;
}
