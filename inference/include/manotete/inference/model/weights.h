#ifndef MANO_INFERENCE_MODEL_WEIGHTS_H
#define MANO_INFERENCE_MODEL_WEIGHTS_H

#include <stddef.h>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/status.h"

/// Loads tensor payloads out of a parsed container.
typedef struct mano_weight_loader mano_weight_loader_t;

/// @return A loader bound to `gguf`, which must outlive it and which the loader
/// does not own, or NULL when it cannot be allocated.
mano_weight_loader_t *mano_weight_loader_create(const mano_gguf_t *gguf);

/// Releases the loader; the container stays with its owner. NULL is a no-op.
void mano_weight_loader_destroy(mano_weight_loader_t *loader);

/// Loads one tensor in its stored form.
/// @param name Tensor name.
/// @param out Receives the new weight, which the caller releases.
/// @return OK, ERR_INVALID for a NULL argument, ERR_NOT_FOUND when the tensor
/// is missing, or ERR_UNSUPPORTED for a storage type this build cannot keep.
mano_status_t mano_weight_loader_load(mano_weight_loader_t *loader,
                                      const char *name, size_t name_size,
                                      mano_packed_weight_t **out);

/// Loads one tensor and dequantizes it to single precision.
/// @param name Tensor name.
/// @param out Receives `out_count` floats the caller frees with `free`.
/// @return OK, ERR_INVALID for a NULL argument, ERR_NOT_FOUND when the tensor
/// is missing, or ERR_UNSUPPORTED for a storage type this build cannot decode.
mano_status_t mano_weight_loader_load_float(mano_weight_loader_t *loader,
                                            const char *name, size_t name_size,
                                            float **out, size_t *out_count);

#endif // MANO_INFERENCE_MODEL_WEIGHTS_H
