#ifndef MANOTETE_INFERENCE_OPS_QUANT_H
#define MANOTETE_INFERENCE_OPS_QUANT_H

#include <cstdint>

namespace manotete::inference::ops {
/** Elements per quantization super-block of the K-quant formats. */
inline constexpr int quant_group_size = 256;

float fp16_to_fp32(std::uint16_t value);

std::uint16_t fp32_to_fp16(float value);

int dequantize_f32(const void *data, std::uint64_t element_count, float *out);

int dequantize_f16(const void *data, std::uint64_t element_count, float *out);

/** element_count Q4_K values, a multiple of 256, are dequantized into out. */
int dequantize_q4_k(const void *blocks, std::uint64_t element_count,
                    float *out);

/** element_count Q6_K values, a multiple of 256, are dequantized into out. */
int dequantize_q6_k(const void *blocks, std::uint64_t element_count,
                    float *out);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_QUANT_H
