#ifndef MANO_GAME_DATA_TONE_H
#define MANO_GAME_DATA_TONE_H

#include <stddef.h>
#include <stdint.h>

/// Expressive tone a speaker asks from an online speech model; a model that
/// documents no instruction channel always speaks Default. It lives apart from
/// the character model because a script line stores one too, and the character
/// model already includes the script header.
typedef enum mano_tts_tone {
    MANO_TTS_TONE_DEFAULT = 0,
    MANO_TTS_TONE_HAPPY,
    MANO_TTS_TONE_SAD,
    MANO_TTS_TONE_ANGRY,
    MANO_TTS_TONE_GENTLE,
    MANO_TTS_TONE_EXCITED,
    MANO_TTS_TONE_FEARFUL,
    MANO_TTS_TONE_COUNT,
} mano_tts_tone_t;

/// The tones the menus offer as choices, every real enumerator in declaration
/// order, listed as enumerators so a screen never builds an option by casting
/// a raw index into the enum.
#define MANO_TTS_TONE_CHOICE_COUNT 7U

/// @param index Choice position in menu order.
/// @return The tone choice at `index` of the menu order, or
/// `MANO_TTS_TONE_COUNT` when `index` is out of range.
mano_tts_tone_t mano_tts_tone_choice(size_t index);

/// @param tone Expressive tone.
/// @return The localized display label of `tone`, borrowed from the
/// process-wide locale, or NULL for an out-of-range value or when the locale
/// is unavailable.
const char *mano_tts_tone_label(mano_tts_tone_t tone);

#endif // MANO_GAME_DATA_TONE_H
