#ifndef MANO_GAME_NET_VOICE_PREP_TYPES_H
#define MANO_GAME_NET_VOICE_PREP_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Progress of the host's voice-preparation pass.
typedef struct mano_voice_prep_state {
    size_t done;
    size_t total;
} mano_voice_prep_state_t;

/// What the host weighs before letting a peer enter the room.
typedef struct mano_voice_gate_inputs {
    bool synthesis_enabled;
    bool model_ready;
    bool role_known;
} mano_voice_gate_inputs_t;

/// Why a peer is kept out of the room by voice preparation.
typedef enum mano_voice_gate_block {
    MANO_VOICE_GATE_NONE = 0,
    MANO_VOICE_GATE_ROLE_UNKNOWN,
} mano_voice_gate_block_t;

#endif // MANO_GAME_NET_VOICE_PREP_TYPES_H
