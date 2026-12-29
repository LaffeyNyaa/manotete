#include "manotete/inference/gpu/cache.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/gpu/backend.h"

uint64_t mano_infer_gpu_hash(mano_infer_hash_input_t input) {
    uint64_t value = input.seed;
    const unsigned char *bytes = (const unsigned char *)input.data;

    for (size_t i = 0; i < input.size; ++i) {
        value ^= (uint64_t)bytes[i];
        value *= 0x100000001b3ULL;
    }

    return value;
}

char *mano_infer_cache_join(const char *directory, const char *name) {
    if (directory == NULL || name == NULL) {
        return NULL;
    }

    const size_t first = strlen(directory);
    const size_t second = strlen(name);

    const bool separator = first != 0U && directory[first - 1U] != '/' &&
                           directory[first - 1U] != '\\' && second != 0U &&
                           name[0] != '/' && name[0] != '\\';

    char *joined = malloc(first + second + (separator ? 1U : 0U) + 1U);

    if (joined == NULL) {
        return NULL;
    }

    memcpy(joined, directory, first);

    if (separator) {
        joined[first] = '/';
    }

    memcpy(joined + first + (separator ? 1U : 0U), name, second + 1U);
    return joined;
}
