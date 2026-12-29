#include "manotete/game/net/voice_prep.h"

mano_voice_gate_block_t
mano_voice_gate_block_of(const mano_voice_gate_inputs_t *inputs) {
    if (inputs == NULL || !inputs->synthesis_enabled || !inputs->model_ready) {
        return MANO_VOICE_GATE_NONE;
    }

    return inputs->role_known ? MANO_VOICE_GATE_NONE
                              : MANO_VOICE_GATE_ROLE_UNKNOWN;
}
