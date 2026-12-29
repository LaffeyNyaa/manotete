#include "manotete/engine/core/base64.h"

#include <stdint.h>

static const char encode_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t mano_base64_encoded_size(size_t size) { return ((size + 2U) / 3U) * 4U; }

mano_status_t mano_base64_encode(const unsigned char *data, size_t size,
                                 char *out, size_t capacity, size_t *written) {
    if (out == NULL || written == NULL || (data == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    const size_t needed = mano_base64_encoded_size(size);

    if (capacity < needed + 1U) {
        return MANO_ERR_RANGE;
    }

    size_t cursor = 0U;

    for (size_t index = 0U; index < size; index += 3U) {
        const unsigned char first = data[index];
        const unsigned char second = index + 1U < size ? data[index + 1U] : 0U;
        const unsigned char third = index + 2U < size ? data[index + 2U] : 0U;

        const uint32_t triple =
            ((uint32_t)first << 16U) | ((uint32_t)second << 8U) | third;

        out[cursor++] = encode_table[(triple >> 18U) & 0x3FU];
        out[cursor++] = encode_table[(triple >> 12U) & 0x3FU];

        out[cursor++] =
            index + 1U < size ? encode_table[(triple >> 6U) & 0x3FU] : '=';

        out[cursor++] = index + 2U < size ? encode_table[triple & 0x3FU] : '=';
    }

    out[cursor] = '\0';
    *written = cursor;
    return MANO_OK;
}

static int decode_digit(char character) {
    if (character >= 'A' && character <= 'Z') {
        return character - 'A';
    }

    if (character >= 'a' && character <= 'z') {
        return character - 'a' + 26;
    }

    if (character >= '0' && character <= '9') {
        return character - '0' + 52;
    }

    if (character == '+' || character == '-') {
        return 62;
    }

    if (character == '/' || character == '_') {
        return 63;
    }

    return -1;
}

mano_status_t mano_base64_decode(const char *text, size_t size,
                                 unsigned char *out, size_t capacity,
                                 size_t *written) {
    if (text == NULL || out == NULL || written == NULL) {
        return MANO_ERR_INVALID;
    }

    uint32_t buffer = 0U;
    unsigned bits = 0U;
    size_t cursor = 0U;

    for (size_t index = 0U; index < size; ++index) {
        const char character = text[index];

        if (character == ' ' || character == '\t' || character == '\n' ||
            character == '\r') {
            continue;
        }

        if (character == '=') {
            break;
        }

        const int digit = decode_digit(character);

        if (digit < 0) {
            return MANO_ERR_PARSE;
        }

        buffer = (buffer << 6U) | (uint32_t)digit;
        bits += 6U;

        if (bits >= 8U) {
            bits -= 8U;

            if (cursor >= capacity) {
                return MANO_ERR_RANGE;
            }

            out[cursor++] = (unsigned char)((buffer >> bits) & 0xFFU);
        }
    }

    if (bits >= 6U) {
        return MANO_ERR_PARSE;
    }

    *written = cursor;
    return MANO_OK;
}
