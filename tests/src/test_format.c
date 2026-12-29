#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/format.h"
#include "manotete/tests/test_harness.h"

void mano_tests_format_placeholders(void) {
    const mano_text_result_t rendered =
        mano_format_render("%d %u %04x %08x %s %zu %lld %.1f", -42, 0xABU, 0xAU,
                           0x3U, "hi", (size_t)7U, -1234567890123LL, 2.5);

    MANO_REQUIRE(rendered.status == MANO_OK);
    MANO_REQUIRE(rendered.text != NULL);

    MANO_CHECK_EQ_STR("-42 171 000a 00000003 hi 7 -1234567890123 2.5",
                      rendered.text);

    free(rendered.text);

    // A literal percent is written %%; a NULL template renders empty text.
    const mano_text_result_t percent = mano_format_render("100%% %s", "ok");
    MANO_REQUIRE(percent.status == MANO_OK);
    MANO_CHECK_EQ_STR("100% ok", percent.text);
    free(percent.text);

    const mano_text_result_t empty = mano_format_render(NULL);
    MANO_REQUIRE(empty.status == MANO_OK);
    MANO_CHECK_EQ_STR("", empty.text);
    free(empty.text);
}
