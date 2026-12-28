#include "manotete/inference/ops/matmul.h"

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
std::uint32_t matmul_tile_rows(weight_type type, std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024U ? 32U : 8U;
}

std::uint32_t matmul_wave_rows(weight_type type, std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8U;
}

std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);
    return (out_dim + rows - 1U) / rows;
}

std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                              std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;
    return quantized && out_dim >= 1024U && rows > 1U ? 4U : 1U;
}

std::uint32_t matmul_seq_groups(weight_type type, std::uint32_t out_dim,
                                std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);
    return (rows + tile - 1U) / tile;
}
} // namespace manotete::inference::ops
