#ifndef MANO_GAME_PLAY_VOICE_RULES_TYPES_H
#define MANO_GAME_PLAY_VOICE_RULES_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/// The wire sentinel for a voice or listener in no scene.
#define MANO_PLAY_VOICE_CONTEXT_NO_SCENE (-1)

/// The room facts the audible rule needs about one voice or one listener. The
/// audio mixer carries them as an opaque token, so they stay game vocabulary.
/// `has_scene` is false while the place is unknown.
typedef struct mano_play_voice_context {
    bool has_scene;
    int32_t scene;
    bool indoor_echo;
} mano_play_voice_context_t;

#endif // MANO_GAME_PLAY_VOICE_RULES_TYPES_H
