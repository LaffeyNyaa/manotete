#ifndef MANO_ENGINE_ONLINE_FISHAUDIO_TYPES_H
#define MANO_ENGINE_ONLINE_FISHAUDIO_TYPES_H

#include <stddef.h>

/// One Fish speech request: the key, model, text and speaker reference id,
/// bundled because four adjacent texts let a model land in the voice slot.
/// Every text is borrowed for the duration of the call.
typedef struct mano_fishaudio_speech {
    const char *api_key;
    size_t api_key_size;
    const char *model;
    size_t model_size;
    const char *text;
    size_t text_size;
    const char *voice;
    size_t voice_size;
} mano_fishaudio_speech_t;

#endif // MANO_ENGINE_ONLINE_FISHAUDIO_TYPES_H
