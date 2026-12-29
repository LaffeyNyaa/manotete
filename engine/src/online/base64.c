#include "manotete/engine/online/base64.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/base64.h"
#include "manotete/engine/core/status.h"

static bool is_standard_digit(char character) {
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') ||
           (character >= '0' && character <= '9') || character == '+' ||
           character == '/';
}

static bool is_ignored(char character) {
    return character == '\r' || character == '\n' || character == ' ';
}

mano_text_result_t mano_online_base64_encode(const uint8_t *data, size_t size) {
    mano_text_result_t result = {0};

    if ((data == NULL && size != 0U) || size > (SIZE_MAX - 2U) / 3U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    const size_t encoded_size = mano_base64_encoded_size(size);

    // The terminator is part of the block, so a length that leaves no room
    // for it would wrap.
    if (encoded_size >= SIZE_MAX) {
        result.status = MANO_ERR_RANGE;
        return result;
    }

    char *text = malloc(encoded_size + 1U);

    if (text == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    size_t written = 0U;

    const mano_status_t status = mano_base64_encode(
        (const unsigned char *)data, size, text, encoded_size + 1U, &written);

    if (status != MANO_OK) {
        free(text);
        result.status = status;
        return result;
    }

    result.status = MANO_OK;
    result.text = text;
    return result;
}

mano_bytes_result_t mano_online_base64_decode(const char *text, size_t size) {
    mano_bytes_result_t result = {0};

    if (text == NULL && size != 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    // The core decoder is a streaming decoder that accepts the URL-safe
    // alphabet, ignores tabs and rejects a lone trailing character. This
    // interface is stricter: up to the first '=' the text may hold only the
    // standard alphabet and line breaks or spaces, and a trailing character
    // without a complete byte is dropped. Validate the whole text here, and
    // hand the core decoder the prefix that ends at the last kept digit.
    size_t digit_count = 0U;
    size_t keep_end = 0U;

    for (size_t index = 0U; index < size; ++index) {
        const char character = text[index];

        if (is_ignored(character)) {
            continue;
        }

        if (character == '=') {
            break;
        }

        if (!is_standard_digit(character)) {
            result.status = MANO_ERR_PARSE;
            return result;
        }

        digit_count += 1U;
        keep_end = index + 1U;
    }

    const size_t trimmed =
        digit_count % 4U == 1U ? digit_count - 1U : digit_count;

    // Keep the digits only: the core decoder would reject the lone trailing
    // character, so cut the prefix at the last kept digit.
    const size_t core_size = trimmed == digit_count ? keep_end : keep_end - 1U;

    const size_t capacity = (trimmed / 4U) * 3U + 3U;
    unsigned char *bytes = malloc(capacity == 0U ? 1U : capacity);

    if (bytes == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    size_t written = 0U;

    const mano_status_t status =
        mano_base64_decode(text, core_size, bytes, capacity, &written);

    if (status != MANO_OK) {
        free(bytes);

        result.status =
            status == MANO_ERR_RANGE ? MANO_ERR_RANGE : MANO_ERR_PARSE;

        return result;
    }

    result.status = MANO_OK;
    result.data = bytes;
    result.size = written;
    return result;
}
