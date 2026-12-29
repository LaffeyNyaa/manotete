#ifndef MANO_GAME_NET_PLAYBACK_SPEAKER_LIST_H
#define MANO_GAME_NET_PLAYBACK_SPEAKER_LIST_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/play/room_types.h"

/// The staged runtime speakers of one flattened script playback.
typedef struct mano_playback_speaker_list {
    mano_play_character_t *items;
    size_t count;
    size_t capacity;
} mano_playback_speaker_list_t;

/// @return The staged index of `source` in `speakers`, appending a runtime
/// character on first use so two lines of the same speaker share one voice.
uint32_t mano_playback_speaker_index(mano_playback_speaker_list_t *speakers,
                                     const void *store,
                                     const mano_character_t *source);

#endif // MANO_GAME_NET_PLAYBACK_SPEAKER_LIST_H
