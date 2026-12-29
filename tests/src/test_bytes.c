#include <stdint.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/hash.h"
#include "manotete/tests/test_harness.h"

void mano_tests_bytes_round_trip(void) {
    uint8_t buffer[16] = {0};
    const uint64_t maximum = UINT64_MAX;

    mano_bytes_put_u16_le(buffer, 0x1234U);
    mano_bytes_put_u32_le(buffer + 2, 0x12345678U);
    mano_bytes_put_u64_le(buffer + 6, 0x0123456789ABCDEFULL);

    MANO_CHECK_EQ_UINT(0x34U, buffer[0]);

    MANO_CHECK_EQ_UINT(0x1234U, mano_bytes_get_u16_le(buffer));

    MANO_CHECK_EQ_UINT(0x12345678U, mano_bytes_get_u32_le(buffer + 2));

    MANO_CHECK_EQ_UINT(0x0123456789ABCDEFULL,
                       mano_bytes_get_u64_le(buffer + 6));

    mano_bytes_put_u64_le(buffer, maximum);

    MANO_CHECK_EQ_UINT(maximum, mano_bytes_get_u64_le(buffer));

    MANO_CHECK_EQ_UINT(0xFFU, buffer[7]);
}

void mano_tests_fnv1a_hash(void) {
    const char *text = "hello";
    uint64_t whole = mano_hash_fnv1a_string(text, 5U);

    uint64_t first = mano_hash_fnv1a_bytes(text, 2U, MANO_HASH_FNV1A_OFFSET);

    uint64_t chained = mano_hash_fnv1a_bytes(text + 2, 3U, first);

    MANO_CHECK_EQ_UINT(whole, chained);

    MANO_CHECK_EQ_UINT(MANO_HASH_FNV1A_OFFSET,
                       mano_hash_fnv1a_bytes("", 0U, MANO_HASH_FNV1A_OFFSET));
}
