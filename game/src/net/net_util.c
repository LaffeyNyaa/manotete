#include "manotete/game/net/net_util.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/net/wire_writer.h"
#include "manotete/game/text/utf8.h"

mano_status_t mano_net_bytes_equal(const uint8_t *left, const uint8_t *right,
                                   size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    if (left != NULL && right != NULL && memcmp(left, right, size) == 0) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

mano_status_t mano_net_hash_equal(const uint8_t *left, const uint8_t *right) {
    return mano_net_bytes_equal(left, right, MANO_HASH_SIZE);
}

bool mano_net_text_empty(const char *text, size_t size) {
    return text == NULL || size == 0U || text[0] == '\0';
}

bool mano_net_text_equal(const char *left, size_t left_size, const char *right,
                         size_t right_size) {
    if (left == NULL) {
        left_size = 0U;
    }

    if (right == NULL) {
        right_size = 0U;
    }

    return left_size == right_size &&
           (left_size == 0U || memcmp(left, right, left_size) == 0);
}

bool mano_net_text_fold_equal(const char *left, size_t left_size,
                              const char *right, size_t right_size) {
    if (left == NULL) {
        left_size = 0U;
    }

    if (right == NULL) {
        right_size = 0U;
    }

    if (left_size != right_size) {
        return false;
    }

    for (size_t index = 0U; index < left_size; ++index) {
        if (mano_utf8_ascii_lower(left[index]) !=
            mano_utf8_ascii_lower(right[index])) {
            return false;
        }
    }

    return true;
}

bool mano_net_name_valid(const char *text, size_t size, size_t capacity) {
    if (text == NULL || size == 0U || size >= capacity) {
        return false;
    }

    size_t offset = 0U;
    size_t length = 0U;
    mano_utf8_trim_ascii(text, size, &offset, &length);

    if (length == 0U) {
        return false;
    }

    for (size_t index = offset; index < offset + length; ++index) {
        const unsigned char character = (unsigned char)text[index];

        if (character < 0x20U || character == 0x7FU) {
            return false;
        }
    }

    return true;
}

mano_status_t mano_net_text_clone(const char *text, size_t size, char **out) {
    if (out == NULL || (text == NULL && size != 0U)) {
        return MANO_ERR_INVALID;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    *out = copy;
    return MANO_OK;
}

mano_text_result_t mano_net_hash_hex(const uint8_t *hash) {
    static const char digits[] = "0123456789abcdef";
    char *hex = malloc(MANO_HASH_HEX_SIZE);

    if (hex == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    for (size_t index = 0U; index < MANO_HASH_SIZE; ++index) {
        hex[index * 2U] = digits[hash[index] >> 4U];
        hex[index * 2U + 1U] = digits[hash[index] & 0x0FU];
    }

    hex[MANO_HASH_SIZE * 2U] = '\0';
    return (mano_text_result_t){MANO_OK, hex};
}

static int hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }

    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }

    if (character >= 'A' && character <= 'F') {
        return character - 'A' + 10;
    }

    return -1;
}

mano_status_t mano_net_hash_from_hex(const char *hex, uint8_t *out) {
    if (hex == NULL || out == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    for (size_t index = 0U; index < MANO_HASH_SIZE; ++index) {
        const int high = hex_digit(hex[index * 2U]);
        const int low = hex_digit(hex[index * 2U + 1U]);

        if (high < 0 || low < 0) {
            return MANO_ERR_NOT_FOUND;
        }

        out[index] = (uint8_t)((high << 4) | low);
    }

    if (hex[MANO_HASH_SIZE * 2U] == '\0') {
        return MANO_OK;
    }

    return MANO_ERR_NOT_FOUND;
}

void mano_net_field_copy(char *field, size_t capacity, const char *text,
                         size_t size) {
    mano_wire_writer_t *writer = mano_wire_writer_create(field, capacity);

    if (writer == NULL) {
        return;
    }

    mano_wire_writer_copy(writer, text, size);
    mano_wire_writer_destroy(writer);
}

bool mano_net_text_contains(const char *haystack, size_t haystack_size,
                            const char *needle, size_t needle_size) {
    if (needle == NULL || needle_size == 0U) {
        return true;
    }

    if (haystack == NULL || needle_size > haystack_size) {
        return false;
    }

    for (size_t offset = 0U; offset <= haystack_size - needle_size; ++offset) {
        if (memcmp(haystack + offset, needle, needle_size) == 0) {
            return true;
        }
    }

    return false;
}

uint64_t mano_net_ticks(void) { return SDL_GetTicks(); }

uint64_t mano_net_jitter(const void *owner, uint64_t min_ms, uint64_t max_ms) {
    if (max_ms <= min_ms) {
        return min_ms;
    }

    const uint64_t seed =
        mano_hash_fnv1a_bytes(owner, sizeof(owner), 0ULL) ^ mano_net_ticks();

    return min_ms + (seed % (max_ms - min_ms + 1U));
}
