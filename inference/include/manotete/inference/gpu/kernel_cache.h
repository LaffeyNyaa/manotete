#ifndef MANO_INFERENCE_GPU_KERNEL_CACHE_H
#define MANO_INFERENCE_GPU_KERNEL_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/backend_types.h"

/// Compiled kernels persisted between launches, so a matching cache skips the
/// shader compilation. Callers hold the device mutex.
typedef struct mano_infer_kernel_cache mano_infer_kernel_cache_t;

/// @return The cache, or NULL on allocation failure; its path is empty when it
/// cannot be resolved.
mano_infer_kernel_cache_t *mano_infer_kernel_cache_create(void);

/// Releases the cache and its directory copy; NULL is a no-op.
void mano_infer_kernel_cache_destroy(mano_infer_kernel_cache_t *cache);

/// Reads the metadata and reports whether it names this fingerprint.
bool mano_infer_kernel_cache_load(mano_infer_kernel_cache_t *cache,
                                  uint64_t fingerprint);

/// Writes this run's kernels and metadata, making the cache valid.
void mano_infer_kernel_cache_store(mano_infer_kernel_cache_t *cache,
                                   mano_infer_backend_state_t *state,
                                   const mano_infer_kernel_t *kernels,
                                   size_t kernel_count, uint64_t fingerprint);

/// @return An imported kernel handle, or NULL when the cache is invalid.
void *mano_infer_kernel_cache_import(mano_infer_kernel_cache_t *cache,
                                     mano_infer_backend_state_t *state,
                                     const char *name);

/// @return True when a compiled kernel is still waiting to be written.
bool mano_infer_kernel_cache_pending(const mano_infer_kernel_cache_t *cache);

#endif // MANO_INFERENCE_GPU_KERNEL_CACHE_H
