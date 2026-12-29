#ifndef MANO_INFERENCE_OPS_WEIGHTS_H
#define MANO_INFERENCE_OPS_WEIGHTS_H

#include <stdint.h>

#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/ops/weights_types.h"
#include "manotete/inference/status.h"

/// A packed weight tensor in the form the file stores it. The handle owns its
/// byte buffer, so a caller can drop the container it was read from.
typedef struct mano_packed_weight mano_packed_weight_t;

/// @return A weight with no buffer, or NULL when it cannot be allocated.
mano_packed_weight_t *mano_packed_weight_create(void);

/// Releases the handle and its buffer; NULL is a no-op.
void mano_packed_weight_destroy(mano_packed_weight_t *weight);

/// Takes ownership of a buffer, releasing the previous one.
/// @param data Buffer the handle later frees with `free`.
/// @param type Storage format of the buffer.
void mano_packed_weight_reset(mano_packed_weight_t *weight, void *data,
                              mano_weight_type_t type);

/// Releases the buffer and resets the format to F32.
void mano_packed_weight_clear(mano_packed_weight_t *weight);

void *mano_packed_weight_data(const mano_packed_weight_t *weight);

mano_weight_type_t mano_packed_weight_type(const mano_packed_weight_t *weight);

/// Device bytes a row span of this weight occupies.
/// @param row_elems Elements per row.
/// @param rows How many rows the span covers.
uint64_t mano_packed_weight_bytes(const mano_packed_weight_t *weight,
                                  uint64_t row_elems, uint64_t rows);

/// Dequantizes one row into `dst`, which holds `row_elems` floats.
/// @param row Row index.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_RANGE when the row lies
/// outside the buffer.
mano_status_t mano_packed_weight_row(const mano_packed_weight_t *weight,
                                     uint64_t row_elems, uint64_t row,
                                     float *dst);

/// @return Bytes the row span at `span` starts at.
size_t mano_weight_row_offset(mano_weight_type_t type,
                              mano_weight_row_span_t span);

/// @return Bytes one row of `row_elems` elements occupies in `type`.
size_t mano_weight_row_bytes(mano_weight_type_t type, uint64_t row_elems);

#endif // MANO_INFERENCE_OPS_WEIGHTS_H
