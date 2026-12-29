#ifndef MANO_GAME_NET_BOT_BRAIN_TONE_H
#define MANO_GAME_NET_BOT_BRAIN_TONE_H

#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/tone.h"

/// One delivery tone the model may name: the English tool token and the tone.
typedef struct mano_tone_token_entry {
    const char *token;
    size_t token_size;
    mano_tts_tone_t tone;
} mano_tone_token_entry_t;

/// @return malloc'ed comma-separated list of accepted tone tokens; caller
/// frees.
char *mano_tone_token_list(void);

/// @return The entry naming `token`, or NULL when unknown.
const mano_tone_token_entry_t *mano_tone_token_find(const char *token,
                                                    size_t token_size);

#endif // MANO_GAME_NET_BOT_BRAIN_TONE_H
