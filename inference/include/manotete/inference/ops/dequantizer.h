#ifndef MANOTETE_INFERENCE_OPS_DEQUANTIZER_H
#define MANOTETE_INFERENCE_OPS_DEQUANTIZER_H

#include <cstdint>
#include <memory>

#include "manotete/inference/ops/tensor_state.h"
#include "manotete/inference/ops/tensor_view.h"

namespace manotete::inference::ops {
/// Writes dequantized weights into a borrowed float output view.
class dequantizer {
  public:
    explicit dequantizer(float *out);
    ~dequantizer();

    dequantizer(const dequantizer &) = delete;
    dequantizer &operator=(const dequantizer &) = delete;
    dequantizer(dequantizer &&other) noexcept;
    dequantizer &operator=(dequantizer &&other) noexcept;

    int f32(const void *data, std::uint64_t element_count);

    int f16(const void *data, std::uint64_t element_count);

    /// @param element_count Number of Q4_K values, a multiple of 256.
    int q4_k(const void *blocks, std::uint64_t element_count);

    /// @param element_count Number of Q6_K values, a multiple of 256.
    int q6_k(const void *blocks, std::uint64_t element_count);

    /// Dequantizes rows.row_count consecutive rows of row_elems elements each,
    /// starting at the flat row index rows.row_begin.
    int rows(const void *weights, weight_type type, std::uint64_t row_elems,
             const row_window &rows);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_DEQUANTIZER_H
