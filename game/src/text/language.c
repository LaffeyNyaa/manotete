#include "manotete/game/text/language.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/utf8.h"

static const char ENGLISH[] = "en";
static const char CHINESE[] = "zh";
static const char JAPANESE[] = "ja";
static const char KOREAN[] = "ko";
static const char RUSSIAN[] = "ru";

static bool is_han(uint32_t codepoint) {
    return (codepoint >= 0x3400U && codepoint <= 0x4DBFU) ||
           (codepoint >= 0x4E00U && codepoint <= 0x9FFFU) ||
           (codepoint >= 0xF900U && codepoint <= 0xFAFFU) ||
           (codepoint >= 0x20000U && codepoint <= 0x3FA1FU);
}

static bool is_kana(uint32_t codepoint) {
    return codepoint >= 0x3040U && codepoint <= 0x30FFU;
}

static bool is_hangul(uint32_t codepoint) {
    return (codepoint >= 0x1100U && codepoint <= 0x11FFU) ||
           (codepoint >= 0x3130U && codepoint <= 0x318FU) ||
           (codepoint >= 0xA960U && codepoint <= 0xA97FU) ||
           (codepoint >= 0xAC00U && codepoint <= 0xD7AFU);
}

static bool is_cyrillic(uint32_t codepoint) {
    return codepoint >= 0x400U && codepoint <= 0x4FFU;
}

const char *mano_text_guess_language(const char *text, size_t size) {
    size_t offset = 0U;

    while (offset < size) {
        const mano_utf8_codepoint_t decoded =
            mano_utf8_decode(text, size, offset);

        offset += decoded.length;

        // A U+0000 code point ends the scan, so a NUL inside the bytes hides
        // everything after it.
        if (decoded.code == 0U) {
            break;
        }

        if (is_han(decoded.code)) {
            return CHINESE;
        }

        if (is_kana(decoded.code)) {
            return JAPANESE;
        }

        if (is_hangul(decoded.code)) {
            return KOREAN;
        }

        if (is_cyrillic(decoded.code)) {
            return RUSSIAN;
        }
    }

    return ENGLISH;
}
