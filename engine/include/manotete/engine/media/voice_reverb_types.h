#ifndef MANO_ENGINE_MEDIA_VOICE_REVERB_TYPES_H
#define MANO_ENGINE_MEDIA_VOICE_REVERB_TYPES_H

#include <stdint.h>

/// One-pole low-pass state of a voice heard through a wall; every utterance
/// keeps its own so one voice's filter tail never leaks into another's.
typedef struct mano_wall_filter {
    float state;
} mano_wall_filter_t;

/// Which reverb unit one voice frame is sent to.
typedef enum mano_reverb_send {
    MANO_REVERB_SEND_DRY = 0,
    MANO_REVERB_SEND_WALL,

    // Muffles the sample like WALL while the muffled signal also feeds the
    // indoor unit, so a voice heard through a wall from an echoing room keeps
    // that room's reverb instead of losing it with the muffle.
    MANO_REVERB_SEND_WALL_INDOOR,
    MANO_REVERB_SEND_INDOOR
} mano_reverb_send_t;

/// The two channels of one voice frame the reverb adds its wet output to;
/// bundled because two adjacent same-typed outputs invite swapping.
typedef struct mano_stereo_frame {
    float *left;
    float *right;
} mano_stereo_frame_t;

#endif // MANO_ENGINE_MEDIA_VOICE_REVERB_TYPES_H
