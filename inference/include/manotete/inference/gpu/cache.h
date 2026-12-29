#ifndef MANO_INFERENCE_GPU_CACHE_H
#define MANO_INFERENCE_GPU_CACHE_H

#include <stddef.h>

/// Identity of the on-disk kernel cache; bump it when the blob layout changes,
/// so stale binaries are never imported.
#define MANO_INFER_SHADER_CACHE_FORMAT "manoteteinf1"

/// @return An owned NUL-terminated join of `directory` and `name`, inserting a
/// `/` when needed; NULL on allocation failure.
char *mano_infer_cache_join(const char *directory, const char *name);

#endif // MANO_INFERENCE_GPU_CACHE_H
