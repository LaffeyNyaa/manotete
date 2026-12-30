#ifndef MANO_INFERENCE_OPS_QUANT_H
#define MANO_INFERENCE_OPS_QUANT_H

#include <stdint.h>

/// Elements per quantization super-block of the K-quant formats.
#define MANO_QUANT_GROUP_SIZE 256

/// Converts a half precision bit pattern to its single precision value.
/// @param value Half precision bits, in the file's little-endian order.
/// @return The widened value; a NaN payload stays a NaN.
float mano_quant_fp16_to_fp32(uint16_t value);

/// Converts a single precision value to a half precision bit pattern, rounding
/// to nearest even and flushing to the format's infinity above its range.
/// @param value Value to narrow.
/// @return The half precision bits.
uint16_t mano_quant_fp32_to_fp16(float value);

#endif // MANO_INFERENCE_OPS_QUANT_H
