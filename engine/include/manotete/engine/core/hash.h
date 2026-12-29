#ifndef MANO_ENGINE_CORE_HASH_H
#define MANO_ENGINE_CORE_HASH_H

#include <stddef.h>
#include <stdint.h>

#define MANO_HASH_FNV1A_OFFSET 14695981039346656037ULL
#define MANO_HASH_FNV1A_PRIME 1099511628211ULL

/// @param seed Previous running state so several buffers chain into one hash.
/// @return Running 64-bit FNV-1a hash of `size` bytes at `data`.
uint64_t mano_hash_fnv1a_bytes(const void *data, size_t size, uint64_t seed);

/// @return 64-bit FNV-1a hash of the C string `text`.
uint64_t mano_hash_fnv1a(const char *text);

/// @return 64-bit FNV-1a hash of `size` bytes at `text`.
uint64_t mano_hash_fnv1a_string(const char *text, size_t size);

#endif // MANO_ENGINE_CORE_HASH_H
