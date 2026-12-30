#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_util.h"
#include "manotete/game/net/resource_store_types.h"

static bool is_extension_char(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9');
}

size_t mano_extension_of(const char *rel, size_t size) {
    if (rel == NULL || size == 0U) {
        return 0U;
    }

    size_t dot = size;

    for (size_t index = size; index > 0U; --index) {
        if (rel[index - 1U] == '.') {
            dot = index - 1U;
            break;
        }
    }

    if (dot == size || size - dot > 17U) {
        return 0U;
    }

    for (size_t index = dot + 1U; index < size; ++index) {
        if (!is_extension_char(rel[index])) {
            return 0U;
        }
    }

    return size - dot;
}

bool mano_is_safe_rel(const char *rel, size_t size) {
    if (rel == NULL || size == 0U || size > MANO_NET_REL_CAPACITY ||
        rel[0] == '/' || rel[size - 1U] == '/') {
        return false;
    }

    size_t start = 0U;

    while (start < size) {
        size_t end = start;

        while (end < size && rel[end] != '/') {
            ++end;
        }

        const size_t length = end - start;

        if (length == 0U) {
            return false;
        }

        bool all_dots = true;

        for (size_t index = start; index < end; ++index) {
            const char ch = rel[index];

            if (ch == '\\' || ch == ':' || ch == '\0') {
                return false;
            }

            if (ch != '.') {
                all_dots = false;
            }
        }

        if (all_dots) {
            return false;
        }

        if (end == size) {
            break;
        }

        start = end + 1U;
    }

    return true;
}

char *mano_rel_key(uint32_t owner, const char *rel, size_t rel_size) {
    char *key = malloc(4U + rel_size + 1U);

    if (key == NULL) {
        return NULL;
    }

    for (int shift = 24; shift >= 0; shift -= 8) {
        key[(24 - shift) / 8] = (char)((owner >> (unsigned)shift) & 0xFFU);
    }

    if (rel_size != 0U && rel != NULL) {
        memcpy(key + 4U, rel, rel_size);
    }

    key[4U + rel_size] = '\0';
    return key;
}

char *mano_digest_key(const uint8_t hash[MANO_HASH_SIZE]) {
    char *key = malloc(MANO_HASH_SIZE + 1U);

    if (key == NULL) {
        return NULL;
    }

    memcpy(key, hash, MANO_HASH_SIZE);
    key[MANO_HASH_SIZE] = '\0';
    return key;
}

bool mano_hash_equals(const uint8_t *left, size_t left_size,
                      const uint8_t *right, size_t right_size) {
    return left_size == MANO_HASH_SIZE && right_size == MANO_HASH_SIZE &&
           mano_net_bytes_equal(left, right, MANO_HASH_SIZE);
}
