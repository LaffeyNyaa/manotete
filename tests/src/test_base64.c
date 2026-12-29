#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/base64.h"
#include "manotete/tests/test_harness.h"

void mano_tests_base64_round_trip(void) {
    const char *text = "Manotete";
    char encoded[64];
    unsigned char decoded[64];
    size_t written = 0U;

    MANO_CHECK_EQ_INT(MANO_OK, mano_base64_encode((const unsigned char *)text,
                                                  strlen(text), encoded,
                                                  sizeof(encoded), &written));

    MANO_CHECK_EQ_STR("TWFub3RldGU=", encoded);
    MANO_CHECK_EQ_UINT(12U, written);

    size_t decoded_size = 0U;

    MANO_CHECK_EQ_INT(MANO_OK,
                      mano_base64_decode(encoded, written, decoded,
                                         sizeof(decoded), &decoded_size));

    MANO_CHECK_EQ_UINT(strlen(text), decoded_size);
    MANO_CHECK(memcmp(decoded, text, decoded_size) == 0);
}
