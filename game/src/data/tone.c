#include "manotete/game/data/tone.h"

#include <stddef.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"

#include "locales_embedded.h"

static const mano_tts_tone_t CHOICES[7] = {
    MANO_TTS_TONE_DEFAULT, MANO_TTS_TONE_HAPPY,  MANO_TTS_TONE_SAD,
    MANO_TTS_TONE_ANGRY,   MANO_TTS_TONE_GENTLE, MANO_TTS_TONE_EXCITED,
    MANO_TTS_TONE_FEARFUL,
};

// The localized label key of every tone, index-aligned with the enum.
static const char *const LABEL_KEYS[7] = {
    mano_i18n_embedded_key_toneDefault, mano_i18n_embedded_key_toneHappy,
    mano_i18n_embedded_key_toneSad,     mano_i18n_embedded_key_toneAngry,
    mano_i18n_embedded_key_toneGentle,  mano_i18n_embedded_key_toneExcited,
    mano_i18n_embedded_key_toneFearful,
};

mano_tts_tone_t mano_tts_tone_choice(size_t index) {
    if (index >= MANO_TTS_TONE_CHOICE_COUNT) {
        return MANO_TTS_TONE_COUNT;
    }

    return CHOICES[index];
}

const char *mano_tts_tone_label(mano_tts_tone_t tone) {
    const size_t index = (size_t)tone;

    if (index >= MANO_TTS_TONE_COUNT) {
        return NULL;
    }

    const mano_locale_t *locale = mano_locale_instance();

    if (locale == NULL) {
        return NULL;
    }

    const char *key = LABEL_KEYS[index];

    return mano_locale_tr(locale, key, strlen(key));
}
