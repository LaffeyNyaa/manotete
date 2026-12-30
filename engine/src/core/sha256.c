#include "manotete/engine/core/sha256.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

static const uint32_t round_constants[64] = {
    0x428A2F98U, 0x71374491U, 0xB5C0FBCFU, 0xE9B5DBA5U, 0x3956C25BU,
    0x59F111F1U, 0x923F82A4U, 0xAB1C5ED5U, 0xD807AA98U, 0x12835B01U,
    0x243185BEU, 0x550C7DC3U, 0x72BE5D74U, 0x80DEB1FEU, 0x9BDC06A7U,
    0xC19BF174U, 0xE49B69C1U, 0xEFBE4786U, 0x0FC19DC6U, 0x240CA1CCU,
    0x2DE92C6FU, 0x4A7484AAU, 0x5CB0A9DCU, 0x76F988DAU, 0x983E5152U,
    0xA831C66DU, 0xB00327C8U, 0xBF597FC7U, 0xC6E00BF3U, 0xD5A79147U,
    0x06CA6351U, 0x14292967U, 0x27B70A85U, 0x2E1B2138U, 0x4D2C6DFCU,
    0x53380D13U, 0x650A7354U, 0x766A0ABBU, 0x81C2C92EU, 0x92722C85U,
    0xA2BFE8A1U, 0xA81A664BU, 0xC24B8B70U, 0xC76C51A3U, 0xD192E819U,
    0xD6990624U, 0xF40E3585U, 0x106AA070U, 0x19A4C116U, 0x1E376C08U,
    0x2748774CU, 0x34B0BCB5U, 0x391C0CB3U, 0x4ED8AA4AU, 0x5B9CCA4FU,
    0x682E6FF3U, 0x748F82EEU, 0x78A5636FU, 0x84C87814U, 0x8CC70208U,
    0x90BEFFFAU, 0xA4506CEBU, 0xBEF9A3F7U, 0xC67178F2U};

struct mano_sha256 {
    uint32_t state[8];
    uint64_t length;
    uint8_t block[64];
    size_t block_size;
};

static uint32_t rotate_right(uint32_t value, unsigned count) {
    return (value >> count) | (value << (32U - count));
}

static void sha256_transform(uint32_t state[8], const uint8_t block[64]) {
    uint32_t words[64] = {0};

    for (size_t index = 0U; index < 16U; ++index) {
        const uint8_t *cell = block + (index * 4U);

        words[index] = ((uint32_t)cell[0] << 24U) | ((uint32_t)cell[1] << 16U) |
                       ((uint32_t)cell[2] << 8U) | ((uint32_t)cell[3]);
    }

    for (size_t index = 16U; index < 64U; ++index) {
        const uint32_t s0 = rotate_right(words[index - 15U], 7U) ^
                            rotate_right(words[index - 15U], 18U) ^
                            (words[index - 15U] >> 3U);

        const uint32_t s1 = rotate_right(words[index - 2U], 17U) ^
                            rotate_right(words[index - 2U], 19U) ^
                            (words[index - 2U] >> 10U);

        words[index] = words[index - 16U] + s0 + words[index - 7U] + s1;
    }

    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];
    uint32_t f = state[5];
    uint32_t g = state[6];
    uint32_t h = state[7];

    for (size_t index = 0U; index < 64U; ++index) {
        const uint32_t sum1 =
            rotate_right(e, 6U) ^ rotate_right(e, 11U) ^ rotate_right(e, 25U);

        const uint32_t choose = (e & f) ^ ((~e) & g);

        const uint32_t temp1 =
            h + sum1 + choose + round_constants[index] + words[index];

        const uint32_t sum0 =
            rotate_right(a, 2U) ^ rotate_right(a, 13U) ^ rotate_right(a, 22U);

        const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = sum0 + majority;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

mano_sha256_t *mano_sha256_create(void) {
    mano_sha256_t *hasher = calloc(1U, sizeof(*hasher));

    if (hasher == NULL) {
        return NULL;
    }

    hasher->state[0] = 0x6A09E667U;
    hasher->state[1] = 0xBB67AE85U;
    hasher->state[2] = 0x3C6EF372U;
    hasher->state[3] = 0xA54FF53AU;
    hasher->state[4] = 0x510E527FU;
    hasher->state[5] = 0x9B05688CU;
    hasher->state[6] = 0x1F83D9ABU;
    hasher->state[7] = 0x5BE0CD19U;
    return hasher;
}

void mano_sha256_destroy(mano_sha256_t *hasher) { free(hasher); }

void mano_sha256_update(mano_sha256_t *hasher, const void *data, size_t size) {
    const uint8_t *bytes = (const uint8_t *)data;

    hasher->length += (uint64_t)size * 8U;

    while (size > 0U) {
        const size_t room = sizeof(hasher->block) - hasher->block_size;
        const size_t take = size < room ? size : room;

        memcpy(hasher->block + hasher->block_size, bytes, take);
        hasher->block_size += take;
        bytes += take;
        size -= take;

        if (hasher->block_size == sizeof(hasher->block)) {
            sha256_transform(hasher->state, hasher->block);
            hasher->block_size = 0U;
        }
    }
}

mano_sha256_digest_t mano_sha256_finish(mano_sha256_t *hasher) {
    const uint64_t bit_length = hasher->length;
    const uint8_t padding = 0x80U;

    mano_sha256_update(hasher, &padding, 1U);
    hasher->length = bit_length;

    const uint8_t zero = 0U;

    while (hasher->block_size != 56U) {
        mano_sha256_update(hasher, &zero, 1U);
        hasher->length = bit_length;
    }

    uint8_t length_bytes[8] = {0};

    for (size_t index = 0U; index < 8U; ++index) {
        length_bytes[7U - index] =
            (uint8_t)((bit_length >> (index * 8U)) & 0xFFU);
    }

    memcpy(hasher->block + 56U, length_bytes, 8U);
    sha256_transform(hasher->state, hasher->block);

    mano_sha256_digest_t digest = {{0}};

    for (size_t index = 0U; index < 8U; ++index) {
        digest.bytes[index * 4U] =
            (uint8_t)((hasher->state[index] >> 24U) & 0xFFU);

        digest.bytes[index * 4U + 1U] =
            (uint8_t)((hasher->state[index] >> 16U) & 0xFFU);

        digest.bytes[index * 4U + 2U] =
            (uint8_t)((hasher->state[index] >> 8U) & 0xFFU);

        digest.bytes[index * 4U + 3U] = (uint8_t)(hasher->state[index] & 0xFFU);
    }

    hasher->length = 0U;
    hasher->block_size = 0U;
    hasher->state[0] = 0x6A09E667U;
    hasher->state[1] = 0xBB67AE85U;
    hasher->state[2] = 0x3C6EF372U;
    hasher->state[3] = 0xA54FF53AU;
    hasher->state[4] = 0x510E527FU;
    hasher->state[5] = 0x9B05688CU;
    hasher->state[6] = 0x1F83D9ABU;
    hasher->state[7] = 0x5BE0CD19U;
    return digest;
}

mano_sha256_digest_t mano_sha256_hash(const void *data, size_t size) {
    mano_sha256_t *hasher = mano_sha256_create();

    mano_sha256_update(hasher, data, size);

    mano_sha256_digest_t digest = mano_sha256_finish(hasher);

    mano_sha256_destroy(hasher);
    return digest;
}

void mano_sha256_hex(mano_sha256_digest_t digest, char *out) {
    static const char digits[] = "0123456789abcdef";

    for (size_t index = 0U; index < 32U; ++index) {
        out[index * 2U] = digits[digest.bytes[index] >> 4U];
        out[index * 2U + 1U] = digits[digest.bytes[index] & 0x0FU];
    }

    out[64U] = '\0';
}

mano_status_t mano_sha256_from_hex(const char *hex, size_t size,
                                   mano_sha256_digest_t *digest) {
    if (hex == NULL || digest == NULL) {
        return MANO_ERR_INVALID;
    }

    if (size < 64U) {
        return MANO_ERR_PARSE;
    }

    for (size_t index = 0U; index < 32U; ++index) {
        uint8_t value = 0U;

        for (size_t half = 0U; half < 2U; ++half) {
            const char character = hex[index * 2U + half];
            unsigned nibble = 0U;

            if (character >= '0' && character <= '9') {
                nibble = (unsigned)(character - '0');
            } else if (character >= 'a' && character <= 'f') {
                nibble = (unsigned)(character - 'a' + 10);
            } else if (character >= 'A' && character <= 'F') {
                nibble = (unsigned)(character - 'A' + 10);
            } else {
                return MANO_ERR_PARSE;
            }

            value =
                (uint8_t)(value | (uint8_t)(nibble << (half == 0U ? 4U : 0U)));
        }

        digest->bytes[index] = value;
    }

    return MANO_OK;
}

mano_status_t mano_sha256_hash_file(const char *path,
                                    mano_sha256_digest_t *digest) {
    if (path == NULL || digest == NULL) {
        return MANO_ERR_INVALID;
    }

    SDL_IOStream *file = SDL_IOFromFile(path, "rb");

    if (file == NULL) {
        return MANO_ERR_IO;
    }

    mano_sha256_t *hasher = mano_sha256_create();
    uint8_t buffer[64U * 1024U];

    for (;;) {
        const size_t read = SDL_ReadIO(file, buffer, sizeof(buffer));

        if (read == 0U) {
            break;
        }

        mano_sha256_update(hasher, buffer, read);
    }

    const bool failed = SDL_GetIOStatus(file) != SDL_IO_STATUS_EOF;

    SDL_CloseIO(file);

    if (failed) {
        mano_sha256_destroy(hasher);
        return MANO_ERR_IO;
    }

    *digest = mano_sha256_finish(hasher);
    mano_sha256_destroy(hasher);
    return MANO_OK;
}
