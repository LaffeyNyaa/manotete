#ifndef MANOTETE_INFERENCE_OPS_QUANT_H
#define MANOTETE_INFERENCE_OPS_QUANT_H

#include <cstdint>

namespace manotete::inference::ops {
/// Elements per quantization super-block of the K-quant formats.
inline constexpr int quant_group_size = 256;

float fp16_to_fp32(std::uint16_t value);

std::uint16_t fp32_to_fp16(float value);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_QUANT_H
