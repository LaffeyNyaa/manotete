#ifndef MANO_ENGINE_UI_TEXT_UNICODE_H
#define MANO_ENGINE_UI_TEXT_UNICODE_H

#include <stdbool.h>
#include <stdint.h>

/// Whether a code point occupies a full-width cell, which decides the
/// line-breaking and the automatic spacing of the rendered text.
/// @param codepoint Code point to classify.
/// @return True for the CJK and Hangul ranges that fill one em.
bool mano_text_is_wide(uint32_t codepoint);

#endif // MANO_ENGINE_UI_TEXT_UNICODE_H
