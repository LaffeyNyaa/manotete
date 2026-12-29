#ifndef MANO_INFERENCE_OPS_MATMUL_H
#define MANO_INFERENCE_OPS_MATMUL_H

#include <stdint.h>

#include "manotete/inference/ops/tensor_types.h"

/// How the GPU matmul kernel tiles one call. These are shape decisions only:
/// the CPU kernels do not read them, and the GPU side reads them to size its
/// workgroups. A Q4_K weight pays off from a thousand output channels up, so
/// the tile grows with the output extent.
uint32_t mano_matmul_tile_rows(mano_weight_type_t type, uint32_t out_dim);

/// Rows one wavefront covers.
uint32_t mano_matmul_wave_rows(mano_weight_type_t type, uint32_t out_dim);

/// Workgroups along the output dimension.
uint32_t mano_matmul_groups(mano_weight_type_t type, uint32_t out_dim);

/// Sequence rows one workgroup accumulates together; a batch otherwise streams
/// the whole weight set once per row, and only the wide quantized paths have
/// the registers to spare.
uint32_t mano_matmul_seq_tile(mano_weight_type_t type, uint32_t out_dim,
                              uint32_t rows);

/// Workgroups along the sequence dimension.
uint32_t mano_matmul_seq_groups(mano_weight_type_t type, uint32_t out_dim,
                                uint32_t rows);

#endif // MANO_INFERENCE_OPS_MATMUL_H
