#ifndef MANO_INFERENCE_OPS_WEIGHTS_TYPES_H
#define MANO_INFERENCE_OPS_WEIGHTS_TYPES_H

#include <stdint.h>

/// Bundled so a row span's element count and row offset can never be swapped at
/// a call.
typedef struct mano_weight_row_span {
    uint64_t row_elems;
    uint64_t row_offset;
} mano_weight_row_span_t;

#endif // MANO_INFERENCE_OPS_WEIGHTS_TYPES_H
