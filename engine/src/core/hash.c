#include "manotete/engine/core/hash.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

uint64_t mano_hash_fnv1a_bytes(const void *data, size_t size, uint64_t seed) {
    const uint8_t *bytes = (const uint8_t *)data;
    uint64_t hash = seed;

    for (size_t index = 0U; index < size; ++index) {
        hash ^= bytes[index];
        hash *= MANO_HASH_FNV1A_PRIME;
    }

    return hash;
}

uint64_t mano_hash_fnv1a(const char *text) {
    size_t size = text == NULL ? 0U : strlen(text);
    return mano_hash_fnv1a_bytes(text, size, MANO_HASH_FNV1A_OFFSET);
}

uint64_t mano_hash_fnv1a_string(const char *text, size_t size) {
    return mano_hash_fnv1a_bytes(text, size, MANO_HASH_FNV1A_OFFSET);
}
