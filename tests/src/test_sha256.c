#include <stdint.h>
#include <string.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/tests/test_harness.h"

static void check_hex(const char *text, const char *expected) {
    char hex[65];

    const mano_sha256_digest_t digest = mano_sha256_hash(text, strlen(text));

    mano_sha256_hex(digest, hex);
    MANO_CHECK_EQ_STR(expected, hex);
}

void mano_tests_sha256_vectors(void) {
    check_hex(
        "", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    check_hex(
        "abc",
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    check_hex(
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    char hex[65];

    const mano_sha256_digest_t digest = mano_sha256_hash("abc", 3U);

    mano_sha256_digest_t decoded;
    mano_sha256_hex(digest, hex);

    MANO_CHECK_EQ_INT(MANO_OK, mano_sha256_from_hex(hex, 64U, &decoded));

    MANO_CHECK(memcmp(digest.bytes, decoded.bytes, 32U) == 0);

    MANO_CHECK_EQ_INT(MANO_ERR_PARSE, mano_sha256_from_hex("zz", 2U, &decoded));
}
