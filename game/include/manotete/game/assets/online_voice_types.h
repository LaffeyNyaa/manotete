#ifndef MANO_GAME_ASSETS_ONLINE_VOICE_TYPES_H
#define MANO_GAME_ASSETS_ONLINE_VOICE_TYPES_H

#include <stddef.h>

#include "manotete/game/assets/voice_types.h"

/// The rate a capture is encoded at and the frame cap it is trimmed to.
typedef struct mano_asset_wav_capture {
    int sample_rate;
    size_t max_samples;
} mano_asset_wav_capture_t;

/// What the provider rule and the character carry for one utterance: which
/// service speaks, the sample to speak with, and the Fish reference id.
typedef struct mano_asset_voice_source {
    const char *provider;
    size_t provider_size;
    const char *sample;
    size_t sample_size;
    const char *reference_id;
    size_t reference_size;
} mano_asset_voice_source_t;

/// The speech model a request would run on: which provider serves it and
/// which model id that provider must list.
typedef struct mano_asset_voice_model_ref {
    const char *provider;
    size_t provider_size;
    const char *model;
    size_t model_size;
} mano_asset_voice_model_ref_t;

/// One cached voice id: the hash key and the enrolled voice id. Both strings
/// are owned, NUL-terminated, and released by
/// `mano_asset_voice_id_map_destroy`.
typedef struct mano_asset_voice_id_entry {
    char *key;
    char *voice_id;
} mano_asset_voice_id_entry_t;

/// Callee-owned map of enrolled online voice ids, stored as a plain collection.
typedef struct mano_asset_voice_id_map {
    mano_asset_voice_id_entry_t *items;
    size_t count;
    size_t capacity;
} mano_asset_voice_id_map_t;

#endif // MANO_GAME_ASSETS_ONLINE_VOICE_TYPES_H
