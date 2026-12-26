#ifndef MANOTETE_INFERENCE_GPU_DEVICE_TYPES_H
#define MANOTETE_INFERENCE_GPU_DEVICE_TYPES_H

#include <cstdint>

namespace manotete::inference::gpu {
/// Handle of a device buffer; 0 is the invalid sentinel.
using buffer_id = std::uint32_t;

/// Weight buffers are read only constants; storage buffers back activations.
enum class buffer_kind : std::uint8_t { Storage = 0, Weight = 1 };

/// Which model owns a device buffer; one device serves both models.
enum class buffer_owner : std::uint8_t { Translation = 0 };

/// 64 byte std140 parameter block submitted with every dispatch.
struct param_block {
    std::uint32_t rows;
    std::uint32_t dim;
    std::uint32_t out;
    std::uint32_t aux0;
    std::uint32_t aux1;
    std::uint32_t aux2;
    std::uint32_t aux3;
    std::uint32_t aux4;
    std::uint32_t aux5;
    std::uint32_t flags;
    std::uint32_t aux6;
    std::uint32_t aux7;
    float eps;
    float scale;
    float f0;
    float f1;
};

/// Binds a buffer to one shader binding slot from 1 to 7.
struct binding {
    std::uint32_t slot;
    buffer_id buffer;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_DEVICE_TYPES_H
