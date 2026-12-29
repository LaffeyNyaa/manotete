#ifndef MANO_GAME_PLAY_VOICE_RULES_H
#define MANO_GAME_PLAY_VOICE_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/voice_reverb_types.h"
#include "manotete/game/play/voice_rules_types.h"

/// Metres a voice carries before it falls silent. The room model owns this
/// because the distance is how its scenes are spaced; the mixer only runs the
/// rule it is handed.
#define MANO_PLAY_VOICE_MAX_DISTANCE 5.0F

/// Packs a context into the opaque token the audio mixer carries. The scene
/// keeps its int32 bit pattern, so the unknown-scene sentinel survives the
/// round trip, and the echo flag rides one bit above it.
uint64_t mano_play_pack_voice_context(const mano_play_voice_context_t *source);

/// Reads back what `mano_play_pack_voice_context` wrote.
mano_play_voice_context_t mano_play_unpack_voice_context(uint64_t packed);

/// Whether a ceiling separates the two positions, making a voice between them
/// imperceptible. The storeys come from the map's own floor height.
bool mano_play_voice_floor_blocked(const float source_position[3],
                                   const float listener_position[3]);

/// Stereo gains for one source at unit volume: both zero when a floor separates
/// it from the listener, otherwise a linear falloff over
/// `MANO_PLAY_VOICE_MAX_DISTANCE`, panned toward the source and split for equal
/// power.
mano_voice_gains_t
mano_play_compute_voice_gains(const float source_position[3],
                              const mano_voice_listener_t *listener,
                              float volume);

/// Which reverberation unit carries an utterance between two contexts. A known
/// pair of different scenes muffles it through a wall and keeps the speaking
/// scene's echo when that scene echoes; a voice in the listener's own scene
/// takes the indoor unit when the source echoes.
mano_reverb_send_t
mano_play_select_reverb(const mano_play_voice_context_t *source,
                        const mano_play_voice_context_t *listener);

/// The room's whole audible rule: gains and send for one source and listener.
mano_voice_acoustics_t
mano_play_voice_acoustics_for(const mano_voice_pose_t *source,
                              const mano_voice_listener_t *listener);

/// The rule to install on `mano_audio_set_rule`, so playback and replay hear
/// exactly the room the helpers above describe.
mano_voice_rule_t mano_play_make_voice_rule(void);

#endif // MANO_GAME_PLAY_VOICE_RULES_H
