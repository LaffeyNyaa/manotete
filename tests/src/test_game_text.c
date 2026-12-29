#include <stddef.h>
#include <string.h>

#include "manotete/game/text/language.h"
#include "manotete/game/text/utf8.h"
#include "manotete/tests/test_harness.h"

static void check_guess_language(void) {
    MANO_CHECK_EQ_STR("en", mano_text_guess_language("hello world", 11U));
    MANO_CHECK_EQ_STR("en", mano_text_guess_language("", 0U));

    MANO_CHECK_EQ_STR("zh",
                      mano_text_guess_language("\xE4\xBD\xA0\xE5\xA5\xBD", 6U));

    const char *kana = "12 \xE3\x81\x93\xE3\x82\x93";
    MANO_CHECK_EQ_STR("ja", mano_text_guess_language(kana, strlen(kana)));

    MANO_CHECK_EQ_STR("ko",
                      mano_text_guess_language("\xEC\x95\x88\xEB\x85\x95", 6U));

    MANO_CHECK_EQ_STR(
        "ru", mano_text_guess_language(
                  "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82", 12U));

    // An embedded NUL stops the scan before any later code point.
    MANO_CHECK_EQ_STR("en", mano_text_guess_language("ab\0\xE4\xBD\xA0", 6U));
}

static void check_prefix_length(void) {
    // 'a' (1 byte), U+4E2D (3 bytes), 'b' (1 byte).
    const char *text = "a\xE4\xB8\xAD"
                       "b";

    MANO_CHECK_EQ_UINT(5U, strlen(text));
    MANO_CHECK_EQ_UINT(0U, mano_text_utf8_prefix_length(text, 5U, 0U));
    MANO_CHECK_EQ_UINT(1U, mano_text_utf8_prefix_length(text, 5U, 1U));
    MANO_CHECK_EQ_UINT(1U, mano_text_utf8_prefix_length(text, 5U, 2U));
    MANO_CHECK_EQ_UINT(1U, mano_text_utf8_prefix_length(text, 5U, 3U));
    MANO_CHECK_EQ_UINT(4U, mano_text_utf8_prefix_length(text, 5U, 4U));
    MANO_CHECK_EQ_UINT(5U, mano_text_utf8_prefix_length(text, 5U, 5U));
    MANO_CHECK_EQ_UINT(5U, mano_text_utf8_prefix_length(text, 5U, 99U));
    MANO_CHECK_EQ_UINT(3U, mano_text_utf8_prefix_length("abcdef", 6U, 3U));

    // A four-byte code point at the end snaps to its lead byte.
    const char *emoji = "x\xF0\x9F\x98\x80";

    MANO_CHECK_EQ_UINT(1U, mano_text_utf8_prefix_length(emoji, 5U, 2U));
    MANO_CHECK_EQ_UINT(1U, mano_text_utf8_prefix_length(emoji, 5U, 4U));
    MANO_CHECK_EQ_UINT(5U, mano_text_utf8_prefix_length(emoji, 5U, 5U));
}

void mano_tests_game_text(void) {
    check_guess_language();
    check_prefix_length();
}
