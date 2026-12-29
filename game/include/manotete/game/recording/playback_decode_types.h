#ifndef MANO_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H
#define MANO_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/clip.h"

/// One finished voice decode; the timeline and the history panel both collect
/// these from the shared sink.
typedef struct mano_voice_decode_result {
    bool ok;
    bool for_seek;
    bool history;
    size_t event;
    uint64_t epoch;
    uint32_t utterance;
    mano_clip_t *clip;
} mano_voice_decode_result_t;

/// List of owned decode results.
typedef struct mano_voice_decode_result_list {
    mano_voice_decode_result_t *items;
    size_t count;
    size_t capacity;
} mano_voice_decode_result_list_t;

#endif // MANO_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H
