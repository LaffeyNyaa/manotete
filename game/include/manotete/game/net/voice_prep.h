#ifndef MANO_GAME_NET_VOICE_PREP_H
#define MANO_GAME_NET_VOICE_PREP_H

#include "manotete/game/net/voice_prep_types.h"

/// @return The voice gate's blocking reason for `inputs`: an unknown role
/// blocks when synthesis is enabled, otherwise nothing blocks admission.
mano_voice_gate_block_t
mano_voice_gate_block_of(const mano_voice_gate_inputs_t *inputs);

#endif // MANO_GAME_NET_VOICE_PREP_H
