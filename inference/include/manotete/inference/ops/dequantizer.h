#ifndef MANO_INFERENCE_OPS_DEQUANTIZER_H
#define MANO_INFERENCE_OPS_DEQUANTIZER_H

#include <stdint.h>

#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/status.h"

/// Widens stored weight blocks into single precision values. One call writes
/// one flat run of output, so the caller keeps its destination buffer and the
/// dequantizer only ever reads its inputs.
typedef struct mano_dequantizer mano_dequantizer_t;

/// @return A decoder that has not been pointed at a destination yet, or NULL
/// when it cannot be allocated.
mano_dequantizer_t *mano_dequantizer_create(void);

/// Releases the handle; NULL is a no-op.
void mano_dequantizer_destroy(mano_dequantizer_t *dequantizer);

/// Points every later call at `out`, which the caller owns and must keep large
/// enough for the element count it passes.
void mano_dequantizer_set_output(mano_dequantizer_t *dequantizer, float *out);

/// Decodes `element_count` values of `type` into the installed destination.
/// @param blocks Raw stored blocks.
/// @return OK, ERR_INVALID for a NULL argument or an element count that is not
/// a whole number of blocks, or ERR_UNSUPPORTED for a format this build cannot
/// decode.
mano_status_t mano_dequantizer_run(mano_dequantizer_t *dequantizer,
                                   mano_weight_type_t type, const void *blocks,
                                   uint64_t element_count);

/// Decodes `row_count` consecutive rows of `row_elems` elements each, starting
/// at `row_begin`, into the installed destination.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_RANGE on an out of range
/// window.
mano_status_t mano_dequantizer_run_rows(mano_dequantizer_t *dequantizer,
                                        mano_weight_type_t type,
                                        const void *weights, uint64_t row_elems,
                                        uint64_t row_begin, uint64_t row_count);

#endif // MANO_INFERENCE_OPS_DEQUANTIZER_H
