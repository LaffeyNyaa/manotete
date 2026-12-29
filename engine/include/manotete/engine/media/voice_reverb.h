#ifndef MANO_ENGINE_MEDIA_VOICE_REVERB_H
#define MANO_ENGINE_MEDIA_VOICE_REVERB_H

#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/voice_reverb_types.h"

/// The voice reverberation shared by the live mix and the offline export: a
/// dark tail for voices heard through a wall, and an indoor unit that adds
/// separated, decaying reflections so its echo stays audible. Both units
/// process mono 48 kHz samples. The handle is opaque and owns both units.
typedef struct mano_voice_reverb mano_voice_reverb_t;

/// Creates the reverb with every delay line zeroed.
/// @param out Receives the new handle, set to NULL on failure; release it with
/// `mano_voice_reverb_destroy`.
/// @return OK, ERR_INVALID for a NULL `out`, or ERR_ALLOC.
mano_status_t mano_voice_reverb_create(mano_voice_reverb_t **out);

/// Releases `reverb`; NULL is a no-op.
void mano_voice_reverb_destroy(mano_voice_reverb_t *reverb);

/// Zeroes both units and their delay lines.
void mano_voice_reverb_reset(mano_voice_reverb_t *reverb);

/// Feeds one dry sample into the chosen send; `WALL` and `WALL_INDOOR` return
/// the muffled dry sample.
/// @param reverb Handle; must not be NULL.
/// @param sample Dry mono sample.
/// @param mode Reverb unit to feed.
/// @param filter Per-utterance wall filter state.
/// @param wet_gain Scales only the reverb send.
/// @return Dry sample to mix.
float mano_voice_reverb_send(mano_voice_reverb_t *reverb, float sample,
                             mano_reverb_send_t mode,
                             mano_wall_filter_t *filter, float wet_gain);

/// Advances both units by one frame and adds their wet returns to `frame`;
/// call once per output frame, after every `send`.
void mano_voice_reverb_frame(mano_voice_reverb_t *reverb,
                             mano_stereo_frame_t frame);

#endif // MANO_ENGINE_MEDIA_VOICE_REVERB_H
