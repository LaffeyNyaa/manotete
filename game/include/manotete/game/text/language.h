#ifndef MANO_GAME_TEXT_LANGUAGE_H
#define MANO_GAME_TEXT_LANGUAGE_H

#include <stddef.h>

/// Guesses the language of `text` from its first identifying code point, for
/// local speech synthesis that only needs to know whether the text already
/// matches the requested voice language. Han code points answer `zh`, kana
/// `ja`, Hangul `ko`, Cyrillic `ru` and anything else `en`.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param size Byte count of `text`.
/// @return A borrowed static language code, valid for the life of the process.
const char *mano_text_guess_language(const char *text, size_t size);

#endif // MANO_GAME_TEXT_LANGUAGE_H
