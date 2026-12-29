#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/tests/test_harness.h"

void mano_tests_utf8_codecs(void) {
    const char *text = "a\xE4\xB8\xAD\xF0\x9F\x98\x80";

    MANO_CHECK_EQ_UINT(3U, mano_utf8_count(text, strlen(text)));

    MANO_CHECK_EQ_UINT(1U, mano_utf8_byte_at(text, strlen(text), 1U));

    MANO_CHECK_EQ_UINT(4U, mano_utf8_byte_at(text, strlen(text), 2U));

    const mano_utf8_codepoint_t point =
        mano_utf8_decode(text, strlen(text), 1U);

    MANO_CHECK_EQ_UINT(0x4E2DU, point.code);
    MANO_CHECK_EQ_UINT(3U, point.length);

    char sanitized[32];
    size_t written = 0U;

    const char *dirty = "ok\x1B[31m"
                        "a\xE2\x80\x8B"
                        "b";

    MANO_CHECK_EQ_INT(
        MANO_OK, mano_utf8_sanitize_display(dirty, strlen(dirty), sanitized,
                                            sizeof(sanitized), &written));

    MANO_CHECK_EQ_STR("ok?[31mab", sanitized);

    char encoded[4];

    MANO_CHECK_EQ_UINT(3U, mano_utf8_encode(0x4E2DU, encoded));

    MANO_CHECK(memcmp(encoded, "\xE4\xB8\xAD", 3U) == 0);

    const mano_utf8_codepoint_t invalid = mano_utf8_decode("\xFF", 1U, 0U);

    MANO_CHECK_EQ_UINT(0xFFFDU, invalid.code);
    MANO_CHECK_EQ_UINT(1U, invalid.length);

    size_t offset = 0U;
    size_t length = 0U;
    mano_utf8_trim_ascii("  hi \n", 6U, &offset, &length);
    MANO_CHECK_EQ_UINT(2U, offset);
    MANO_CHECK_EQ_UINT(2U, length);
}
