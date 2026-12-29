#ifndef MANO_INFERENCE_OPS_TENSOR_STATE_H
#define MANO_INFERENCE_OPS_TENSOR_STATE_H

#include <stdint.h>

#include "manotete/inference/ops/quant.h"

/// Bytes one Q4_K super-block of 256 values occupies.
#define MANO_Q4_K_BLOCK_BYTES 144

/// Bytes one Q6_K super-block of 256 values occupies.
#define MANO_Q6_K_BLOCK_BYTES 210

/// Bytes the packed scale-and-min array of one Q4_K block occupies.
#define MANO_Q4_K_SCALE_BYTES 12

/// Bundled so a Q4_K 6-bit scale can never land in the min slot.
typedef struct mano_k4_scale_pair {
    unsigned char *scale;
    unsigned char *min;
} mano_k4_scale_pair_t;

/// Bundled so a dequantization's first row and row count cannot be exchanged.
typedef struct mano_row_window {
    uint64_t row_begin;
    uint64_t row_count;
} mano_row_window_t;

/// Unpacks the 6-bit scale and min values of Q4_K sub-block `index` out of the
/// packed per-block scale array.
/// @param index Sub-block index, below 8.
/// @param scales The 12 packed bytes of one block.
/// @param out Receives the two unpacked bytes.
void mano_quant_scale_min_k4(int index, const unsigned char *scales,
                             mano_k4_scale_pair_t out);

#endif // MANO_INFERENCE_OPS_TENSOR_STATE_H
