#include "manotete/inference/ops/matmul.h"

#include <stdbool.h>
#include <stdint.h>

#include "manotete/inference/ops/tensor_types.h"

// Pure shape arithmetic shared with the GPU matmul kernel. A Q4_K weight pays
// off from a thousand output channels up, so the tile grows with the output
// extent.

uint32_t mano_matmul_tile_rows(mano_weight_type_t type, uint32_t out_dim) {
    return type == MANO_WEIGHT_TYPE_Q4_K && out_dim >= 1024U ? 32U : 8U;
}

uint32_t mano_matmul_wave_rows(mano_weight_type_t type, uint32_t out_dim) {
    return mano_matmul_tile_rows(type, out_dim) / 8U;
}

uint32_t mano_matmul_groups(mano_weight_type_t type, uint32_t out_dim) {
    const uint32_t rows = mano_matmul_tile_rows(type, out_dim);
    return (out_dim + rows - 1U) / rows;
}

uint32_t mano_matmul_seq_tile(mano_weight_type_t type, uint32_t out_dim,
                              uint32_t rows) {
    const bool quantized =
        type == MANO_WEIGHT_TYPE_Q4_K || type == MANO_WEIGHT_TYPE_Q6_K;

    return quantized && out_dim >= 1024U && rows > 1U ? 4U : 1U;
}

uint32_t mano_matmul_seq_groups(mano_weight_type_t type, uint32_t out_dim,
                                uint32_t rows) {
    const uint32_t tile = mano_matmul_seq_tile(type, out_dim, rows);
    return (rows + tile - 1U) / tile;
}
