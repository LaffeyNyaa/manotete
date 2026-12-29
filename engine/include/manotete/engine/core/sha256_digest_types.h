#ifndef MANO_ENGINE_CORE_SHA256_DIGEST_TYPES_H
#define MANO_ENGINE_CORE_SHA256_DIGEST_TYPES_H

#include <stdint.h>

/// A 32-byte SHA-256 digest.
typedef struct mano_sha256_digest {
    uint8_t bytes[32];
} mano_sha256_digest_t;

#endif // MANO_ENGINE_CORE_SHA256_DIGEST_TYPES_H
