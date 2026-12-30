#include "manotete/game/net/bot_brain_tone.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"

static const mano_tone_token_entry_t TONE_TOKENS[] = {
    {"happy", 5U, MANO_TTS_TONE_HAPPY},
    {"sad", 3U, MANO_TTS_TONE_SAD},
    {"angry", 5U, MANO_TTS_TONE_ANGRY},
    {"gentle", 6U, MANO_TTS_TONE_GENTLE},
    {"excited", 7U, MANO_TTS_TONE_EXCITED},
    {"fearful", 7U, MANO_TTS_TONE_FEARFUL},
};

static const size_t TONE_TOKEN_COUNT =
    sizeof(TONE_TOKENS) / sizeof(TONE_TOKENS[0]);

char *mano_tone_token_list(void) {
    size_t total = 0U;

    for (size_t index = 0U; index < TONE_TOKEN_COUNT; ++index) {
        total += TONE_TOKENS[index].token_size + 2U;
    }

    char *out = malloc(total + 1U);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;

    for (size_t index = 0U; index < TONE_TOKEN_COUNT; ++index) {
        if (index != 0U) {
            out[used++] = ',';
            out[used++] = ' ';
        }

        memcpy(out + used, TONE_TOKENS[index].token,
               TONE_TOKENS[index].token_size);

        used += TONE_TOKENS[index].token_size;
    }

    out[used] = '\0';
    return out;
}

const mano_tone_token_entry_t *mano_tone_token_find(const char *token,
                                                    size_t token_size) {
    if (token == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < TONE_TOKEN_COUNT; ++index) {
        if (TONE_TOKENS[index].token_size == token_size &&
            memcmp(TONE_TOKENS[index].token, token, token_size) == 0) {
            return &TONE_TOKENS[index];
        }
    }

    return NULL;
}

mano_tts_tone_t mano_bot_tone_from_token(const char *token, size_t token_size) {
    const mano_tone_token_entry_t *entry =
        mano_tone_token_find(token, token_size);

    return entry != NULL ? entry->tone : MANO_TTS_TONE_DEFAULT;
}

const char *mano_bot_tone_token(mano_tts_tone_t tone) {
    static const char *const TOKENS[] = {"",       "happy",   "sad",    "angry",
                                         "gentle", "excited", "fearful"};

    if ((size_t)tone < sizeof(TOKENS) / sizeof(TOKENS[0])) {
        return TOKENS[tone];
    }

    return "";
}
