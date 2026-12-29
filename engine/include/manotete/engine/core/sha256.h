#ifndef MANO_ENGINE_CORE_SHA256_H
#define MANO_ENGINE_CORE_SHA256_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/sha256_digest_types.h"
#include "manotete/engine/core/status.h"

/// Incremental SHA-256 hasher, for streams too large to buffer in one call.
typedef struct mano_sha256 mano_sha256_t;

/// @return The digest of `size` bytes at `data`.
mano_sha256_digest_t mano_sha256_hash(const void *data, size_t size);

/// Encodes `digest` as 64 lowercase hexadecimal characters plus terminator.
/// @param out Buffer receiving at least 65 bytes.
void mano_sha256_hex(mano_sha256_digest_t digest, char *out);

/// Parses the first 64 hexadecimal characters of `hex`.
/// @return OK and writes `digest`, or ERR_PARSE when the input is not hex.
mano_status_t mano_sha256_from_hex(const char *hex, size_t size,
                                   mano_sha256_digest_t *digest);

/// Creates a hasher in its initial state.
mano_sha256_t *mano_sha256_create(void);

/// Releases `hasher`; NULL is a no-op.
void mano_sha256_destroy(mano_sha256_t *hasher);

/// Feeds `size` bytes at `data` into the running hash.
void mano_sha256_update(mano_sha256_t *hasher, const void *data, size_t size);

/// Finishes the running hash and resets the hasher to its initial state.
mano_sha256_digest_t mano_sha256_finish(mano_sha256_t *hasher);

/// Hashes the file at `path`.
/// @return OK and writes `digest`, or ERR_IO when the file cannot be read.
mano_status_t mano_sha256_hash_file(const char *path,
                                    mano_sha256_digest_t *digest);

#endif // MANO_ENGINE_CORE_SHA256_H
